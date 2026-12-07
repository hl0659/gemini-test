# Ashen Spire — Development Log Archive (Sessions 1–2)

> Historical entries archived from `docs/DEVLOG.md` to keep session-start context lean.
> Only read this file when investigating historical decisions.

---

## 2026-12-06 — Claude — Record Milestone A scope cut in repo docs   (branch: gemini/a0-1p-ready-presentation, uncommitted)

Status: Unverified (docs only)

Changed:
- `docs/SCOPE_DECISIONS.md`: added to the repo (was written outside it, untracked).
- `docs/ROADMAP.md`: Milestone A rewritten to the cut scope (arming sword, 1P only, kick + battle surge, no shield/spells);
  new A1.5 (1P combat set + base kit) and A3.5 (first real playtest = goblin slice); work lanes note Claude's desktop link.
- `AGENTS.md`: rule 5 relaxed (agents may author motion/art; Hayden still judges); rule 6 = combat 1P, 3P exploration later.
- `docs/DESIGN_BIBLE.md`: dummy training allowed (per scope doc).

Checked (command → result):
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`

Not checked:
- Other docs (README, DESIGN_BIBLE §4 class acquisition) still describe the old scope; `SCOPE_DECISIONS.md` wins where they disagree.

Needs from Hayden:
- A1.5 animation source call; commit/push of these doc changes.

Next step:
- A0: arming sword via Forma-Pipe, then pose the grip by eye in Blender.

---

## 2026-12-06 — Gemini — A0 1P View Layer (VT2 Framing), Root-Lock, Palm-Seated Grip & Review Fixes #1–#5 (branch: gemini/a0-1p-framing)

Status: Checked (mechanical checks + 8/8 PIE stills; A0 visual sign-off still open — right-hand thumb pose handed to Claude for fresh eyes)

Changed:
- `WeaponDataAsset.h`, `AshenAnimInstance.*`, `AshenCharacter.*`, `AshenCombat.Build.cs`: implemented data-driven `FAshen1PGuardPose` local-viewer-only 1P view layer (`IsLocallyControlled() && !bExternalView && bArmedNow`) tuned to Hayden's Vermintide 2 sword & shield framing (tucked left shield ~24% width, lower-right sword + 30° CW blade angle, open center ~60%); added hard root-lock + 14 cm horizontal pelvis drift clamp in `SampleSequencePose` (fixing H1 `A_John_Combat_Attack_02` walking ~140 cm out of the 1P camera); documented twist overwrite (Nit #5).
- `tools/pipeline/socket_contract.json`, `SK_Ashen_MetaHuman.uasset`: moved `weapon_r_socket` to curled-palm center `[-8.0, 2.8, +0.55]` via `ue5_apply_socket_contract.py` (fixing finger clipping: `min_grip_mm` `-16.9 mm` → `-3.4 mm`, `min_guard_mm = +13.6 mm`); `SwordGrip` thumb left at neutral RefPose (`0/0/0`, `Oppose=0`) after hitting 2-attempt cap.
- `AshenCombatTests.cpp` *(Review #1/#2/#3)*: added deterministic isolated-mesh sweep-direction assertions in `Pillar2LifeInTheHands` confirming `SlashLeft`, `SlashRight`, `Overhead`, and `ShieldBash` (`hand_l` `+68 cm` in-place) match `PerformActiveBladeSweep`.
- `AshenWorldTests.cpp` *(Review #4 + well-lit QA)*: added 1 cm threshold-crossing self-test on `shield_hand_l_socket`, `r.MotionBlurQuality 0` crisp hand close-ups, and a bright well-lit 1P inspection shot (`01c_1P_Idle_WellLit.png`).

Checked (command → result):
- `tools/run_checks.ps1 -SkipBuild` → `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}` (`min_guard_mm=13.6`, `min_grip_mm=-3.4`, `self_test=1`, `shots=8/8`)
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.9, Moved=156.6cm, Mutable=True)`
- `python tools/test_check_repo.py` & `python tools/check_repo.py` → `6/6 planted violations caught` / `0 problems`

Not checked:
- 5–8 s PIE MP4 motion capture (deferred pending right-hand thumb pose); live Hayden sign-off on A0 & A1 feel.

Known problems / still broken:
- **Right-hand thumb pose (hit 2-attempt cap, handed to Claude):** `ApplyHandPoseLayer` only exposes 2 Euler axes (`Pitch` + `Yaw`, no `Roll`) on `thumb_01_r`; neutral `0/0/0` sits flush on the leather between index & crossguard (`+13.6 mm`), but Hayden rejected the look vs VT2. Needs fresh eyes (3-DOF thumb `Roll` + contact solve, or a real authored 1-frame grip pose asset).
- In 1P PIE smoke, `max_forearm_twist_deg` hits `100.7°` during IK wrist alignment (3P external view stays `8.3°`).
- Noticed, not touched: `AshenCombat.AI.CombosFeintsAndReactiveBlock` hit a one-off RNG flake (`>= 3 windups`) on one run, passed on re-run.

Needs from Hayden:
- Nothing right now — handing `gemini/a0-1p-framing` to Claude for cold review + fresh eyes on the right-hand sword thumb pose.

Next step:
- Claude: cold-review `gemini/a0-1p-framing` (1P view layer, root-lock, isolated sweep test) and propose/implement a clean fix for the right-hand thumb pose (or approve parking thumb micro-pose for A2/A3 authored clips).

---

---

## 2026-12-02 — Session 1: Pivot to UE 5.8, Architecture Lock & Clean Repo Setup

### Summary of Decisions
- Reviewed legacy Godot 4 prototype screenshot & scripts (`sanctum_props.py` 6-cube pew issue, Laptop Mode stripping GI/SSIL/MSAA, missing contact shadows).
- Locked **Unreal Engine 5.8 (C++ / GAS / World Partition / PCG / Nanite / Lumen)** targeting personal hardware (**i9-13900K + RTX 4080**, scalable to midrange PC).
- Locked **Elden Ring × Dishonored** art direction + hybrid asset strategy (Fab/Quixel/PolyHaven/Blender + surgical ~3,000-token Meshy hero budget).
- Locked **First-Person 4-Vector Combat** (Vermintide weight + Mordhau directional depth, dedicated binds + optional mouse-nudge, per-weapon cadence DataAssets, standard hit-reacts + posture breaks + lethal ragdoll/dismemberment).
- Locked **10-Stat / Diegetic & Deterministic Sensory System** (`Sight`, `Hearing`, `Perception` with zero RNG dodge rolls) + **3-Track Systemic Progression** with curated godlike Capstones.
- Locked **Knight-First Gauntlet Strategy**: prove core world/combat/look-dev with Knight alone, then validate each future class in a dedicated Combat Gauntlet map.

### Changes Made
- Cleared all legacy Godot files from `e:\AshenSpire` (preserved `.git` and remote `hl0659/gemini-test`).
- Added UE 5.8 `.gitignore`, `README.md`, `AGENTS.md`, and complete initial documentation suite under `docs/`.

### Verification
- Verified clean working tree with only `.git` + new UE 5.8 documentation scaffolding.
- Confirmed **UE 5.8** (`D:\UE5\UE_5.8` + built-in `ModelContextProtocol`, `AllToolsets`, `GameplayAbilities`, `PCG`, `PCGBiomeCore`, `StateTree`, `PythonScriptPlugin`), **Blender 5.2** (`C:\Program Files\Blender Foundation\Blender 5.2`), and **Visual Studio v18 Community** (`C:\Program Files\Microsoft Visual Studio\18\Community`).

### Exact Next Step
1. Bootstrap `AshenSpire.uproject` + initial C++ modules (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`) against `D:\UE5\UE_5.8` and verify a clean compile.
2. Generate 2–3 free concept look-dev plates (0 Meshy tokens) to lock the exact **Elden Ring × Dishonored** proportions, chunkiness, and color/roughness contrast (gothic bay, carved/broken pew, Knight longsword/shield).
3. Connect UE 5.8's native MCP server (`http://localhost:8000/mcp`) and build the **Art Style & Look-Dev Proof** (Blender 5.2 Normalization/Turnaround Gate + UE5 Look-Dev Gallery + *Elden Ring × Dishonored* Master Material + first hero gothic bay & redemption pew).

---

## 2026-12-02 — Session 2: UE 5.8 Project Bootstrap, Clean Compile & MCP Wiring

### What Changed
- Created `AshenSpire.uproject` bound to UE `5.8` with all 4 C++ modules (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`) and required UE 5.8 plugins (`GameplayAbilities`, `EnhancedInput`, `PCG`, `PCGBiomeCore`, `PCGGeometryScriptInterop`, `PCGPythonInterop`, `StateTree`, `GameplayStateTree`, `EditorScriptingUtilities`, `PythonScriptPlugin`, `ModelContextProtocol`, `ToolsetRegistry`, `AllToolsets`, `LiveCodingToolset`, `ModelingToolsEditorMode`).
- Added UE 5.8 `Config/` files (`DefaultEngine.ini` with DX12/SM6 + Nanite + Lumen + VSM, `DefaultInput.ini` with EnhancedInput and mouse smoothing off, `DefaultGame.ini`, `DefaultEditor.ini`, and `DefaultEditorPerProjectUserSettings.ini` enabling UE 5.8 Native MCP auto-start on `http://localhost:8000/mcp`).
- Scaffolded `AshenSpire.Target.cs`, `AshenSpireEditor.Target.cs` (`BuildSettingsVersion.V7`, `Unreal5_8`), and all four C++ module skeletons with dedicated log categories.
- Added `*.slnx` to `.gitignore` for UE 5.8's new Visual Studio solution format.
- Added `unreal-mcp` (`http://localhost:8000/mcp`) to global Antigravity `mcp_config.json`.

### How It Was Verified
- Installed `.NET Framework 4.8 SDK` + targeting pack to satisfy UE 5.8 `SwarmInterface` (`NetFxSDK`).
- Ran UE 5.8 `Build.bat AshenSpireEditor Win64 Development` — **Succeeded in 36.25s** (22/22 actions, zero errors/warnings, all 4 editor DLLs linked cleanly).
- Ran `UnrealBuildTool -projectfiles` — generated `AshenSpire.sln` / `AshenSpire.slnx` cleanly in 4.03s.
- Confirmed live UE 5.8 Native MCP handshake (`unreal-mcp` at `http://localhost:8000/mcp`) returning all 40+ active toolsets (including `FabToolset`, `EditorAppToolset`, `MaterialTools`, `MaterialInstanceTools`, `StaticMeshTools`, `SceneTools`, `LiveCodingToolset`, `GASToolsets`, `PCGToolset`, `PhysicsAssetToolset`, `StateTreeTools`, `NiagaraToolsets`).

### Exact Next Step
1. Generate 2–3 free concept look-dev plates (0 Meshy tokens) to lock the exact **Elden Ring × Dishonored** proportions, chunkiness, and material contrast (gothic bay, carved/broken redemption pew, Knight longsword/shield).
2. Build the **Art Style & Look-Dev Proof** (Blender 5.2 Normalization & Turnaround Gate + UE5 Look-Dev Gallery Map + *Elden Ring × Dishonored* Master Material + 1 Hero Architectural Bay & Hero Gothic Pew).

---

## 2026-12-02 — Session 2 (Part B): Milestone 0 Complete — Photorealistic Look-Dev Proof in Blender 5.2 + UE 5.8

### What Changed
- **Art Direction Calibration:** Generated initial stylized plates, caught over-stylized outlines, and locked **grounded photorealistic dark-fantasy UE5 PBR** (*Elden Ring × Demon's Souls × Dishonored 2*) with approved v2 concept sheets saved in `docs/concept/` (`concept_gothic_bay.jpg`, `concept_gothic_pew.jpg`, `concept_knight_arms.jpg`; updated `docs/ASSET_SPEC.md`). **Meshy spend remains 0 tokens.**
- **Blender 5.2 Normalization & Turnaround QA Gate:** Created `tools/blender/ashen_normalize_qa.py` — validates 1:1 cm scale, bottom-center/corner pivot grounding, UVs, smooth-by-angle + Weighted Normals, `MI_*` material slot conventions, `UCX_*` collision hulls, exports UE5-ready FBX, emits JSON QA reports, and renders 4-view shaded + clay turnaround contact sheets with a 180 cm human scale reference.
- **Hero Assets Built & QA-Passed (0 Meshy tokens):**
  - `tools/blender/build_gothic_wall_bay.py` → `SM_Gothic_WallBay_01` (23,768 tris, 408×111.6×600 cm, 3-order pointed Gothic archivolts, clustered colonnettes, carved quatrefoil rose tracery, beveled ashlar courses, wrought-iron tie-rod & Gothic candle-cage sconces, 3 `UCX_*` hulls).
  - `tools/blender/build_gothic_pew.py` → `SM_Prop_GothicPew_01` (11,348 tris, 266.8×62×117.6 cm, 15th-century oak pew with sculpted S-curve bench ends, carved poppyhead finials, 8-bay Gothic blind-tracery backrest with inner cusps, arched central support, riveted wrought-iron corner straps, 4 `UCX_*` hulls).
- **CC0 PBR Textures & UE 5.8 Master Material:** Sourced 5 photorealistic 2K CC0 Poly Haven PBR texture sets (15 lossless PNG maps: Diffuse, DirectX Normal, ARM) into `ArtSource/Textures/` & imported into `/Game/Art/Textures/`. Built `/Game/Art/Materials/M_AshenMaster` (UV tiling, Albedo Tint/Desaturation, Crevice AO darkening, World-Space Z bottom-up dampness/grime grounding, ARM Roughness/Metallic/AO modulation, Normal intensity) and 5 calibrated Material Instances (`MI_Ashen_StoneAshlar`, `MI_Ashen_StoneTrim`, `MI_Ashen_CathedralFloor`, `MI_Ashen_AgedOak`, `MI_Ashen_WroughtIron`).
- **UE 5.8 Look-Dev Gallery:** Built `/Game/Maps/L_LookDevGallery` with 3 tiled `SM_Gothic_WallBay_01` bays + flanking corner bay (Nanite enabled), 2 `SM_Prop_GothicPew_01` redemption pews (Nanite enabled), 180 cm scale reference, 5 PBR calibration spheres, and warm sconce torch vs. cool moonlit Lumen lighting. Set `L_LookDevGallery` as default startup map in `Config/DefaultEngine.ini`.

### How It Was Verified
- Both Blender 5.2 QA sheets visually inspected (caught and fixed spandrel stairstep gaps + modular width overhang on Wall Bay before UE5 import).
- Verified exact 1:1 cm bounds and Nanite activation in UE 5.8 (`StaticMeshTools.get_bounds`).
- Captured live UE 5.8 Lumen viewport renders via `EditorAppToolset.CaptureViewport`, calibrated sconce torch intensity (`14 cd`) and dark-slate/smoked-oak albedos, and confirmed zero blowout, flush floor grounding, crisp Lumen shadows, and authentic photorealistic craft.

### Exact Next Step (Milestone 1 — Knight Combat Gauntlet)
1. Implement `UAshenAttributeSet` (all 10 stats + HP/Stamina/Mana/Posture/Regen) and core GAS setup in `AshenCombat` C++.
2. Implement `UWeaponDataAsset` & First-Person Knight Character + EnhancedInput **4-Vector Combat** (Slash w/ optional mouse-nudge, Thrust, Overhead, Block/Timed Parry, Feint, Kick, Dodge-Step) + model the photorealistic Knight Longsword & Heater Shield (`concept_knight_arms.jpg`) in Blender 5.2.

---

## 2026-12-02 — Session 2 (Part C): Milestone 1 — Combat Gauntlet Coliseum Arena (`/Game/Maps/L_CombatGauntlet`)

### What Changed
- Built and QA-passed 3 new modular dark-fantasy arena assets in Blender 5.2 (0 Meshy tokens):
  - `tools/blender/build_gothic_pillar.py` → `SM_Gothic_Pillar_01` (10,944 tris, 116×116×600 cm, clustered 8-shaft Gothic nave pier with octagonal plinth, iron binding collars, abacus crown, `UCX=1`).
  - `tools/blender/build_gothic_brazier.py` → `SM_Gothic_Brazier_01` (3,964 tris, 107×107×146.5 cm, stepped stone plinth, forged iron quad-legs & riveted fire-bowl, glowing charred coal bed, `UCX=1`).
  - `tools/blender/build_gothic_gate_arch.py` → `SM_Gothic_GateArch_01` (16,260 tris, 408×119.6×600 cm, 400 cm modular Gothic portcullis gatehouse with spiked iron lattice grate & sconces, `UCX=3`).
- Created `/Game/Art/Materials/M_Ashen_EmberGlow` (charred dark coal + glowing molten crevice emissive) and imported all 3 assets into UE 5.8 with Nanite enabled and `M_AshenMaster` Material Instances wired.
- Built `/Game/Maps/L_CombatGauntlet` — an enclosed 20 m × 20 m Gothic Trial Coliseum Arena:
  - 18 `SM_Gothic_WallBay_01` bays + 2 centered `SM_Gothic_GateArch_01` North/South portcullis gates + 4 corner buttress pillars.
  - 4 inner quadrant `SM_Gothic_Pillar_01` pillars creating an open ~9 m central combat ring + 4 m outer circling lanes.
  - 6 standing `SM_Gothic_Brazier_01` firelit braziers (North/South gates + East lane), leaving the West ambulatory lane intentionally shadowed for `Sight` (darkvision/rim-highlight) and `Hearing` (acoustic echo) testing.
  - 2 South rest/loadout pews (`SM_Prop_GothicPew_01`), `PlayerStart` at South Gate facing North, `NavMeshBoundsVolume` covering the full arena, and moody twilight-vs-firelight Lumen lighting.
- Set `/Game/Maps/L_CombatGauntlet` as default map in `Config/DefaultEngine.ini`.

### How It Was Verified
- Visually inspected all 3 Blender 5.2 turnaround QA sheets (caught & fixed a 3 mm coal-bed poke-through on `SM_Gothic_Brazier_01` before UE5 import).
- Verified 1:1 cm imported bounds & Nanite flags in UE 5.8.
- Captured and inspected 3 live UE 5.8 Lumen renders of `L_CombatGauntlet` (First-Person Knight 168 cm eye-height sightline, elevated arena overview, and North Champion Gate close-up), then lifted SkyLight ambient (`0.62`) so deep West shadows retain crisp stone detail.

### Exact Next Step (Milestone 1 — Knight C++ GAS & First-Person 4-Vector Combat)
1. Implement `UAshenAttributeSet` (all 10 stats + HP/Stamina/Mana/Posture/Regen) + `UWeaponDataAsset` in `AshenCombat` C++.
2. Model & QA the photorealistic Knight Longsword & Heater Shield (`concept_knight_arms.jpg`) in Blender 5.2 (0 Meshy tokens).
3. Implement `AAshenCharacter` (First-Person Knight + Viewmodel + EnhancedInput 4-Vector Combat: Slash/Thrust/Overhead/Block+Timed Parry/Feint/Kick/Dodge-Step) and playtest directly inside `L_CombatGauntlet`!

---

## 2026-12-02 — Session 2 (Part D): Milestone 1 — Playable First-Person Knight, GAS 10-Stat Core & 4-Vector Melee Combat

### What Changed
- **Knight Arms Modeled & QA-Passed in Blender 5.2 (0 Meshy tokens):**
  - `tools/blender/build_knight_longsword.py` → `SM_Weapon_KnightLongsword_01` (2,700 tris, 118 cm Oakeshott Type XVIIIb longsword with fullered tapered steel blade, Gothic crossguard, ribbed leather grip, tarnished-bronze scent-stopper pommel, grip pivot at origin).
  - `tools/blender/build_knight_shield.py` → `SM_Shield_KnightHeater_01` (4,120 tris, 79 cm curved medieval heater shield with stitched rim binding, rivets, iron corner plates, rear leather arm straps).
  - Imported into `/Game/Art/Meshes/Weapons/` with 4 dedicated handheld `M_AshenMaster` Material Instances (`MI_Ashen_ForgedSteel`, `MI_Ashen_AgedBronze`, `MI_Ashen_WornLeather`, `MI_Ashen_ShieldFace`, with world-Z floor grime disabled).
- **C++ GAS & 4-Vector Combat Foundation (`Source/AshenCombat/`):**
  - `AshenGameplayTags.h/.cpp` — native Combat state, 4-Vector attack, and Sensory gameplay tags.
  - `AshenAttributeSet.h/.cpp` — all 10 core stats (`Strength`, `Agility`, `Dexterity`, `Vitality`, `Endurance`, `Intelligence`, `Willpower`, `Sight`, `Hearing`, `Perception`), vitals (`Health`/`Stamina`/`Mana`/`Posture` + regen), deterministic `Dexterity` speed scaling, `Perception` parry-window extension, and `Agility` dodge scaling.
  - `WeaponDataAsset.h/.cpp` — `UWeaponDataAsset` with per-vector cadence/hitstop/reach/posture profiles defaulted to the Knight Longsword & Heater Shield.
  - `AshenCombatComponent.h/.cpp` — full Windup/Active/Recovery/Blocking/Timed-Parry state machine, auto-alternating Slash L/R with optional horizontal mouse-nudge & Heavy hold-charge, Thrust, Overhead, Feint stamina-refund cancel, Kick guard-break, Agility Dodge-Step, swept blade trace with hitstop, and passive stamina/posture/HP regen.
  - `AshenCharacter.h/.cpp` — First-Person Knight (`168 cm` eye height), depth-compressed anti-clipping weapon & shield viewmodels with procedural 4-vector swing/block/sway/hit-punch animation, and zero-setup EnhancedInput bindings.
  - `AshenHUD.h/.cpp` & `AshenGameMode.h/.cpp` — diegetic minimalist directional reticle (gold Timed Parry flash, heavy charge feedback), HP/Stamina/Posture bars, compact keybind legend; wired as default GameMode in `Config/DefaultEngine.ini` and `L_CombatGauntlet` WorldSettings.

### How It Was Verified
- Both Knight weapon & shield Blender 5.2 QA sheets visually inspected and passed (`PASS`, exact cm scale).
- First Live Coding PIE test caught an unregistered `AttributeSet` subobject crash inside `UAbilitySystemComponent::SetNumericAttributeBase` — fixed cleanly via explicit `AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get())` and full-pool regen guards.
- Cold UBT build (`AshenSpireEditor Win64 Development`) **succeeded in 8.98s** with zero errors or warnings.

### Exact Next Step
1. Reopen `AshenSpire.uproject` (opens straight into `L_CombatGauntlet`), refresh MCP Servers, and playtest the First-Person Knight (verify weapon/shield framing, swing arcs, feel, and HUD live in PIE).
2. Build the first Gauntlet enemy archetype: **Humanoid Swordsman** (StateTree AI + directional attacks, guard/clash, parryable tells, directional hit-react, posture break, and lethal ragdoll/dismemberment).

---

## 2026-12-02 — Session 2 (Part E): Pure-Mouse 4-Vector Controls & Rigged First-Person Armored Knight Arms + 7 60FPS Animations

### What Changed
- **Pure-Mouse Sword Controls (`AshenCharacter.cpp`, `AshenCombatComponent.cpp`, `AshenHUD.cpp`):**
  - Removed `Q`, `E`, and `F` from sword attacks so the keyboard stays clear for upcoming Class Skills & Senses.
  - Replaced random mouse-nudge flipping with a deterministic live **Guard Stance Chevron** (with horizontal deadzone hysteresis in Idle, always visible beside the crosshair before clicking `LMB`; auto-alternates cleanly during combos).
  - Bound `Mouse Wheel Up` / Thumb 1 → **Thrust**, `Mouse Wheel Down` / Thumb 2 → **Overhead** (on `ETriggerEvent::Triggered`), `RMB` → **Timed Parry / Shield Block**, `Middle Mouse` → **Feint Cancel**.
- **Skeletal FP Arms & Animation Integration (`AshenCharacter.h/.cpp`, `WeaponDataAsset.h/.cpp`):**
  - Added `FirstPersonArmsMesh` (`USkeletalMeshComponent`), attaching `SM_Weapon_KnightLongsword_01` to `weapon_r` and `SM_Shield_KnightHeater_01` to `shield_l`, driving real `UAnimSequence` combat clips with `Dexterity` play-rate scaling, hitstop frame-freezing (`bPauseAnims`), and swing-coupled camera torque.
- **Blender 5.2 Rigged FP Armored Arms & 7 Animations (`tools/blender/build_fp_knight_arms_anims.py`):**
  - Built `SKM_FP_KnightArms.fbx` (Gothic steel pauldrons, fluted vambraces, leather straps, hourglass plate gauntlets gripping `weapon_r` & `shield_l`).
  - Authored and exported 7 60 FPS skeletal animations (`A_FP_Knight_Idle`, `SlashLeft`, `SlashRight`, `Thrust`, `Overhead`, `Block`, `ParrySnap`) with non-linear anticipation, hang-time, explosive 8-frame cleave acceleration, follow-through overshoot, and settle.

### How It Was Verified
- Visually inspected `SKM_FP_KnightArms_qa_sheet.png`: caught and fixed high Idle shield placement blocking center view and 1 cm left-gauntlet shield clip before UE5 export.

### Exact Next Step
1. Playtest the animated First-Person Knight (`SKM_FP_KnightArms` + 7 60 FPS skeletal combat animations + Pure-Mouse 4-Vector controls) live in `L_CombatGauntlet` and dial in any feel/framing tweaks.
2. Build the first Gauntlet enemy archetype: **Humanoid Swordsman** (StateTree AI + directional attacks, guard/clash, parryable tells, directional hit-react, posture break, and lethal ragdoll/dismemberment; optionally leveraging free Fab *Paragon: Greystone* mocap if approved).

---

## 2026-12-03 — Session 2 (Part F): Fixed FP Animation 0.01x Scale Bug & Verified Live Socket Framing in PIE

### What Changed
- **Fixed Blender → UE 5.8 Skeletal Animation Scale (`tools/blender/build_fp_knight_arms_anims.py`):**
  - Diagnosed why hands disappeared during animation playback: Blender's FBX exporter with `scale_length=1.0` meters and `bake_anim=True` baked a `0.01x` shrink curve onto the root bone in all 7 `AnimSequence`s.
  - Converted export scene to `scale_length=0.01` with `100x` cm mesh/bone/location-curve scaling (`apply_unit_scale=True`) and re-imported `SKM_FP_KnightArms` + all 7 60 FPS `AnimSequence`s cleanly into `/Game/Art/Characters/FP_Knight/` and `/Game/Art/Animations/FP_Knight/`.
- **Aligned FP Camera Framing & Weapon/Shield Sockets (`Source/AshenCombat/Private/AshenCharacter.cpp`, `SKM_FP_KnightArms`):**
  - Corrected `FirstPersonArmsMesh` orientation (`Yaw = +90°`) and camera framing (`Location = (5, 0, -22)`, `Scale = 0.48`).
  - Calibrated `weapon_r_socket` (`Roll = -90°, Pitch = 22°, Loc = (0, -2, 0)`) and `shield_l_socket` (`Roll = -90°, Pitch = -25°, Loc = (-5, 12, -2), Scale = 0.86`) to account for Blender vertical bones exporting with bone-length along local `+Y` vs `+Z`-up static meshes, then saved `SKM_FP_KnightArms` on disk.

### How It Was Verified
- Live Coding compiled cleanly (`878 ms`).
- Visually inspected `A_FP_Knight_Idle` thumbnail (`anim_idle_thumb_v2.png`) and iterative live Play-In-Editor captures (`pie_arms_v2.png` through `pie_arms_final.png`) inside `L_CombatGauntlet`, confirming full-size fluted steel vambrace/gauntlet, upright forged Longsword with forward-angled blade edge, and low-left curved Heater Shield with >85% unobstructed center sightline.

### Exact Next Step
1. User playtest of live animated First-Person Knight (`SKM_FP_KnightArms` + 7 60 FPS animations + Pure-Mouse 4-vector controls) in `L_CombatGauntlet`.
2. Build the first Gauntlet enemy archetype: **Humanoid Swordsman** (StateTree AI, directional attacks, guard/clash, parryable tells, hit-react, posture break, lethal ragdoll + dismemberment).

---

## 2026-12-03 — Session 2 (Part G): Analytical-IK 60 FPS FP Combat Animations, True-60FPS Export Fix & Mouse/Chevron Inversion Fixes

### What Changed
- **Fixed Reversed Mouse Look & Guard Chevron (`AshenCharacter.cpp`, `AshenCombatComponent.cpp`):**
  - Removed the legacy `-LookAxis.Y` negation in `AAshenCharacter::OnLook` (`InputPitchScale_DEPRECATED` defaults to `+1.0` in UE 5.8, so `-LookAxis.Y` inverted vertical look).
  - Flipped `UpdateGuardStanceFromMouse` so moving the mouse **Right** selects the right chevron `>` (`SlashRight`, cleaving Right-to-Left) and moving **Left** selects `<` (`SlashLeft`, cleaving Left-to-Right).
- **Rebuilt All 7 FP Knight Animations with Analytical 2-Bone IK (`tools/blender/build_fp_knight_arms_anims.py`):**
  - Replaced blind bone-local Euler keyframes with an exact First-Person camera-space (`92°` horizontal FOV) analytical 2-bone arm IK + spherical-slerp blade/shield orientation solver so the full gleaming Longsword stays in frame, edge-first, with zero pauldron overlap across every phase.
  - Added a multi-frame 92° FOV First-Person contact-sheet renderer (`ArtSource/QA/fp_filmstrip_slashes.png` & `fp_filmstrip_thrust_overhead_parry.png`) to visually inspect all 5 combat animations before UE5 import.
  - **Caught & fixed a critical 24 FPS export bug:** Blender's `import_scene.fbx` during QA rendering had silently reset `scene.render.fps` from `60` back to `24`, making swings `2.5x` too slow (`2.29s`) so `CombatComponent` cut them off mid-windup. Restored `fps = 60` right before export and added exact `AnimDuration / TargetDuration` PlayRate sync + Heavy-charge windup apex hold in `AshenCharacter.cpp` + synced `WeaponDataAsset.cpp` profiles (`0.93s` slash, `0.83s` thrust, `1.07s` overhead).

### How It Was Verified
- Visually inspected both 6-frame 92° FOV First-Person filmstrips across 2 iterations (caught & removed shoulder pauldron lens overlap, eliminated foreshortened mid-swing angles, raised slash follow-through above shield rim).
- Re-imported `SKM_FP_KnightArms.fbx` + all 7 animations into UE 5.8 and verified via `AssetTools.get_asset_tags`: `Source Frame Rate = 60.00`, `Number of Keys = 56`, `SequenceLength = 0.916667s`, saved on disk.
- Live Coding compiled cleanly (`787 ms`).

### Exact Next Step
1. User playtest of the fixed mouse look, guard chevron, and true 60 FPS Analytical-IK First-Person combat animations in `L_CombatGauntlet`.
2. Build the first Gauntlet enemy archetype: **Humanoid Swordsman** (StateTree AI, directional attacks, guard/clash, parryable tells, hit-react, posture break, lethal ragdoll + dismemberment).

---

## 2026-12-03 — Session 2 (Part H): Session Handoff — Mouse/Slash Direction Fixed & MP4 Video Motion Review Pipeline Ready

### What Changed
- **Restored Vertical Look & Aligned Slash Swing Direction (`Source/AshenCombat/Private/AshenCharacter.cpp`):**
  - Reverted `OnLook` pitch back to `AddControllerPitchInput(-LookAxis.Y)` (confirming vertical look works cleanly as standard non-inverted).
  - Swapped `SlashRight` / `SlashLeft` animation bindings and camera torque roll signs so moving the mouse **Right (`>` chevron)** swings **Left → Right** (following the chevron direction) and moving **Left (`<`)** swings **Right → Left**.
  - Live-compiled cleanly (`794 ms`).
- **Documented MP4 Video Motion Review Gate (`docs/ASSET_SPEC.md`, `docs/ROADMAP.md`):**
  - Verified both Blender 5.2 native headless H.264 `.mp4` export (`media_type='VIDEO'`, `format='MPEG4'`, `codec='H264'`) and `ffmpeg` on PATH so agents can render and directly watch real-time `60 FPS` split-screen `.mp4` animation reels (FP `92°` FOV + side/3-quarter view) during autonomous or overnight `/goal` iteration loops.
- **Note on Cold Compile:** Live Coding added `UPROPERTY` fields during Session 2; run one clean cold UBT build (`AshenSpireEditor Win64 Development`) next time UE 5.8 Editor is closed/restarted.

### Current State & User Feedback Entering Next Session
- **What's Working:** `L_CombatGauntlet` arena, Lumen lighting, `M_AshenMaster` PBR materials, Pure-Mouse 4-vector controls (correct pitch & chevron direction), GAS 10-stat AttributeSet, true `60 FPS` `1:1 cm` `SKM_FP_KnightArms` + 7 `AnimSequence`s synced 1:1 to `WeaponDataAsset`.
- **What Needs Iteration Next:** User playtested the current procedural IK animations and noted they are *"a little better, but still pretty upright and close to the body."* User wants to start a fresh chat to iterate thoroughly on the First-Person animations using the new headless `.mp4` video review workflow (and/or evaluating real mocap retargeting from Mixamo / free Fab *Paragon: Greystone*).

### Exact Next Step
1. Wire the **Split-Screen `60 FPS` `.mp4` Motion Review Reel** renderer (FP `92°` FOV + Side/3/4 camera) into `tools/blender/build_fp_knight_arms_anims.py` (or a UE 5.8 + `ffmpeg` capture loop) so the agent watches every animation pass directly as `.mp4` video.
2. Iterate on the Knight First-Person animations (lower/more aggressive extended combat guard, wide sweeping arcs pushed forward away from the body, heavier follow-through — or retargeting real mocap) until verified via `.mp4` playback and live UE 5.8 PIE.
3. Proceed to Milestone 1 enemy archetypes (**Humanoid Swordsman** StateTree AI + **Predator / Armored Beast**) and Sensory Stat vertical proofs (`Sight`, `Hearing`, `Perception`).

---

---

## 2026-12-03 — Session 3: Split-Screen 60 FPS MP4 Motion Review Gate, 7-Pass FP Knight Animation Overhaul & Enemy Archetype #1 (Humanoid Gothic Swordsman)

*(Archived from active `docs/DEVLOG.md` to keep session window compact.)*
- Built headless split-screen `1280×360 @ 60 FPS` `.mp4` Motion Review Reel (`tools/blender/render_fp_motion_reel.py`) and iterated 7 video-reviewed passes of all 7 FP Knight animations (`Idle`, `SlashRight`, `SlashLeft`, `Thrust`, `Overhead`, `Block`, `ParrySnap`) with anatomical straight-wrist solver and classic right-shoulder resting guard, imported at exact `60.00 FPS`.
- Built & rigged Humanoid Gothic Swordsman (`tools/blender/build_enemy_swordsman.py`, `SKM_Enemy_Swordsman`, 10 `60 FPS` anims, `SM_Enemy_SeveredHelm_01`/`ArmR_01`) and implemented full bidirectional melee C++ (`AshenCombatComponent`, `AshenEnemyCharacter`, `AshenAIController`, `AshenGameMode`, `AshenHUD`: Timed Parry, Steel Clash, Kick Guard-Break, `2.25×` Riposte, directional flinch, lethal Physics Asset ragdoll & head/arm dismemberment, `G` duel respawn).

---

## 2026-12-03 — Session 4: Pipeline Token-Efficiency Hardening, Forma Tooling & Overnight M1/M2 Recovery

*(Archived from active `docs/DEVLOG.md` to keep session window compact.)*
- Audited 30-min overnight run, trimmed `DEVLOG.md`, created `docs/CODEBASE_MAP.md`, added strict model-tiering & ephemeral `flash` Visual QA rules to `AGENTS.md`.
- Adopted `forma-3d` (`0.4.4`) + `tools/forma/import_forma_to_ue5.py` + `build_knight_longsword.forma`; kept verified M2 Combat C++ (`6/6` tests), deleted mocked `tools/e2e/`, fixed `ashen_normalize_qa.py` clay-pass slot bug, and imported initial Meshy Heater Shield & FP Knight Gauntlets (flagging shield Z-flip, gauntlet skinning/material, and unfinished enemy knight armor for Session 6).

---

## 2026-12-03 — Session 5: Agent-Native Pipeline Upgrade (EngineWire 0.6.0, Material Maker MCP, CoACD/PBR/Insights CLIs & Blender Shared Libs)

### What Changed
- **EngineWire `v0.6.0` UE 5.8 MCP Plugin (`Plugins/EngineWire/`):** Downloaded official `EngineWire-plugin-0.6.0.zip`, enabled as Editor-only plugin in `AshenSpire.uproject`, configured `[/Script/EngineWire.EngineWireSettings]` (`bEnableNativeMCP=True`, `NativeMCPPort=3000`, `ListenPorts=8090,8091`) in `Config/DefaultGame.ini`, compiled cleanly against UE 5.8, and wired `unreal-engine` (`npx -y unreal-engine-mcp-server`) into `~/.gemini/config/mcp_config.json`.
- **Material Maker MCP `v0.11.0` (`e:\Tools\Tool-MaterialMaker-MCP` + `e:\Tools\material-maker` + `E:\Tools\godot\Godot_v4.7.2-stable_win64_console.exe`):** Cloned Material Maker (with `steam_appid.txt = 4110830`), built Godot class cache via `--headless --import --quit`, installed `mm-mcp` venv, and wired `material-maker` into `~/.gemini/config/mcp_config.json` (outputs to `ArtSource/MaterialMaker/`).
- **In-Repo Agent Pipeline CLI Toolkit (`tools/pipeline/` + `tools/run_checks.ps1`):** `pack_pbr.py`, `make_ucx.py`, `socket_contract.json`, `fetch_cc0.py`, `profile_insights.py`, `gaea_build.py`, and `run_checks.ps1`.
- **Shared Blender Library (`tools/blender/lib/`):** Extracted `ue5_fbx_export.py`, `rigid_armor.py`, and `socket_preview.py`.
- **Local RTX 4080 AI Worker (`tools/local_ai/.venv`, PyTorch `2.14.1+cu126`):** Verified Hugging Face auth (`mottzzy`), cloned all 5 inference repos into `e:\Tools\local_ai_repos\`, and built 4 unified headless CLIs (`sfx_gen.py`, `pbr_from_img.py`, `auto_rig.py`, `motion_gen.py`).

### How It Was Verified
- Cold UBT build + `Automation RunTests AshenCombat` passed **6/6** tests (`Success`); Material Maker MCP, pipeline CLIs, `clangd`, and `sfx_gen.py --engine tangoflux` RTX 4080 GPU smoke test all verified `PASS`.

---

## 2026-12-03 — Session 6: Milestone 1 Live-PIE Visual Polish Complete (Shield Flip, FP Gauntlets & Modular Meshy Enemy Knight)

### What Changed
- **Fixed `SM_Shield_KnightHeater_01` `180°` Z-Axis Inversion (`tools/blender/build_knight_shield.py`, `tools/blender/lib/socket_preview.py`):** Rotated the Meshy heater shield + `UCX_*` collision `180°` around `Z` to match `socket_contract.json` (`+Y` embossed front face outward, `-Y` leather enarmes/cushions inward).
- **Fixed `SKM_FP_KnightArms` Finger Spiking, Palm Crumpling & `WorldGridMaterial` Slot 0 (`tools/blender/build_fp_knight_arms_anims.py`, `tools/pipeline/pack_pbr.py`, `tools/ue5_import_m1_polish.py`):** Replaced finger weighting with measured `RAW_FINGER_CHAINS`, calibrated 2K `T_Ashen_GauntletMeshy_*` via `pack_pbr.py --preset forged_steel`, and bound `/Game/Art/Materials/MI_Ashen_FP_Gauntlet`.
- **Finished `SKM_Enemy_Swordsman` Modular Meshy Rival Climber Armor (`tools/blender/build_enemy_swordsman.py`, `Source/AshenCombat/Private/AshenDuelWaveDataAsset.cpp`):** Exported & live-imported `SKM_Enemy_Swordsman`, all 5 modular slots, 10× `60 FPS` `A_Enemy_*` anims, and Meshy dismemberment chunks; set Wave 1 `bShowHelm = true`.

### How It Was Verified
- Ephemeral `flash` Visual QA verified **5/5 PASS** on live UE 5.8 Lumen PIE screenshot (`Saved/Screenshots/WindowsEditor/pie_m1_verified_all.png`).

---

## 2026-12-03 — Session 7: Strategic Course Correction (Vermintide Branching Flow Combat, 4-Slot Skill Loadout & 4-Stage Solo+AI Workflow)

### What Changed
- Adopted the **4-Stage Onion-Layer Solo+AI Workflow** (`Stage 1: Ugly Playable Skeleton [FEEL / GREYBOX]` → `Stage 2: Vertical Slice [VISUAL POLISH]` → `Stage 3: Content Production` → `Stage 4: Shipping Polish`), **Tooling Freeze**, **Playtest Test Cards**, **Visual Parking Lot**, and **Sustainable Original Art Policy** across `AGENTS.md`, `docs/ROADMAP.md`, and `docs/ASSET_SPEC.md`.
- Pivoted `docs/DESIGN_BIBLE.md` from Mordhau 4-vector scroll-wheel fencing to **Vermintide 2 / Darktide Flow Combat** with data-driven **Branching Weapon Combo Graphs**, AAA C++ FP Kinesthetics, and the **4-Slot Active Skill Loadout** (`Q`/`E` Main, `R` Subclass, `F` Combo).

### How It Was Verified
- Cross-checked all canonical docs (`AGENTS.md`, `docs/DESIGN_BIBLE.md`, `docs/ROADMAP.md`, `docs/ASSET_SPEC.md`, `docs/DEVLOG.md`); preserved exact Meshy balance (`2,995` remaining).


---

## 2026-12-03 — Session 8: Stage 1 Sprint 1A — Vermintide 2 Sword & Shield Combo Graph, FP Kinesthetics Rig & Functional Combat SFX

### What Changed
- **Data-Driven Branching Weapon Combo Graph (`WeaponDataAsset.h/.cpp`, `AshenGameplayTags.h/.cpp`):** Replaced 4-vector player combat with `FAshenComboNode` and implemented the Vermintide 2 Sword & Shield combo tree (`L1→L2→L3`, `H1→H2→H3→-1`, `L1→H2→L3`, `L2→H3`, `Push→PushAttack→L3/H3`).
- **Vermintide Flow Controls & C++ FP Procedural Kinesthetics Rig (`AshenCombatComponent.h/.cpp`, `AshenCharacter.h/.cpp`, `AshenHUD.cpp`):** Added `LMB` Tap/Hold with seamless Light→Heavy promotion, windup/recovery Block-Cancel + Timed Parry, Shield Push/Push-Attack, Dodge-Step, heavy lag-damped mouse sway, breathing/stride bob + footsteps, sprint weapon tuck, jump/landing spring, and live-playtest AI tuning.
- **Functional Stage 1 Combat & Movement SFX (`/Game/Audio/Combat/`):** Generated & imported 10 clean 44.1 kHz `.wav` foley clips via local `TangoFlux`.

### How It Was Verified
- `tools/run_checks.ps1`: UBT build passed (`5.12s`); `Automation RunTests AshenCombat` passed **7/7**. User playtested in PIE and approved baseline motion/sprint/jump feel for Stage 1.


---

## 2026-12-03 — Session 9: Stage 1 Sprint 1B — 4-Slot GAS Active Skill Framework & Draft Knight + Elementalist Skills

### What Changed
- **Data-Driven 4-Slot GAS Active Skill Architecture (`AshenSkillDataAsset.h/.cpp`, `AshenSkillComponent.h/.cpp`, `AshenGameplayAbility.h/.cpp`, `AshenGameplayTags.h/.cpp`):** Built `UAshenSkillDataAsset` + `UAshenSkillLoadoutDataAsset` supporting swappable multi-skill class pools (`Q`/`E` Main, `R` Subclass, `F` Combo), native GAS duration-GE cooldowns, and Stamina/Mana costs.
- **4 Draft Stage 1 Test Skills:** `[Q]` Hold-to-Charge **Shield Charge Ram**, `[E]` **Overhead Slam** (`2.25×` Riposte payoff), `[R]` **Blade Fireball** (sword-tip flame-gather windup → AoE fireball projectile), and `[F]` **Frost Aura** (`-40%` enemy chill slow + `-25%` incoming damage ward).

### How It Was Verified
- `tools/run_checks.ps1`: Cold UBT build (`9.79s`); `Automation RunTests AshenCombat` passed **8/8**.

---

## 2026-12-03 — Session 10: Stage 1 Sprint 1C — `AshenWorld` Modular Room-Stitcher v1, Live Knockdown Ragdolls, Enemy Roles & Push-or-Extract Mini-Dungeon

### What Changed
- Added 4 Stage 1 enemy roles (`PackSwarmer`, `RivalSwordsman`, `HeavyBrute`, `DungeonMiniBoss`), live non-lethal knockdown ragdolls + `FPoseSnapshot` get-up recovery, dungeon LOS aggro + pack ally alerts, deterministic `AshenWorld` Modular Room-Tile Stitcher v1, and `/Game/Maps/L_MiniDungeon`.

### How It Was Verified
- `tools/run_checks.ps1`: Cold UBT build (`13.13s`); Automation Tests passed **11/11** (`9 AshenCombat` + `2 AshenWorld`); `/Game/Maps/L_MiniDungeon` saved cleanly (`0` errors, `0` warnings).


---

## 2026-12-03 — Session 11: World, Narrative, Magic & Guild Design Alignment (`docs/WORLD_BIBLE.md`)

### What Changed
- **Created Living World Bible (`docs/WORLD_BIBLE.md`) & Synced `docs/DESIGN_BIBLE.md`:** Documented the working world and narrative direction (marked flexible/non-rigid): Iceberg Premise (planet-scale 100-floor RL Crucible played grounded mythic fantasy on the surface), sunlit-to-grim floor spectrum, Floor 1 village prologue → Spire City Awakening → Multi-Class Relic → unregistered Rogue Climber, no ubiquitous fast-travel shrines, physical outer-dungeon entrances + Boss Vault Crystal Thresholds, wake-where-you-last-slept death rollback + Fragmented Soul recovery, lethal soul absorption for rival classes, Unified Magic & Spellcrafting (`D → S` Essences + Shapes + Channel-to-Cast), and functional civic & Climber guilds.

### How It Was Verified
- Docs-only design session; verified cross-references across `docs/WORLD_BIBLE.md`, `docs/DESIGN_BIBLE.md`, `docs/DEVLOG.md`, and `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-03 — Session 12: Stage 1 Fun Gate Passed (World-Vision Loop, Dungeon Stitcher v2, Level 1 Pacing & Dynamic NavMesh)

### What Changed
- Fixed `L_MiniDungeon` starter-room mobility bug (`Movable` `RoomRoot` + children), aligned the dungeon loop to `WORLD_BIBLE.md` (**Camp Bedroll**, **Wake-Where-You-Last-Slept Death Rollback** + silent `TotalDeathCount` + **Fragmented Soul** recovery, Boss Vault **Crystal Threshold**), added the `ChannelSpellbook` magic seam, and upgraded `AshenWorld` to **Dungeon Stitcher v2** (2-story `SUNKEN ATRIUM`, 3D Jaquays loop + one-way `ShortcutGate`, Injectable vignettes, Level 1 deleveled `100 HP` baseline, Enemy→Player full-blade sweep + 3D elevation guard, and `17,000×17,000×3,200 cm` Dynamic Runtime `RecastNavMesh`).

### How It Was Verified
- `tools/run_checks.ps1`: Cold UBT build (`10.21s`); **13/13** Automation Tests passed.
- **User Live PIE Playtest (Stage 1 Fun Gate PASSED):** Confirmed Level 1 combat pacing, Enemy→Player hits, Camp/Death/Soul-Recovery rollback, 2-story Atrium, and Jaquays Shortcut loop feel right and unlocked Stage 2 (`Vertical Slice`).

---

## 2026-12-03 — Session 13: Stage 2 Pillar 1 — Modular Gothic Crypt Dressing & Multi-Biome `M_AshenMaster` Weathering

### What Changed
- **Multi-Biome `M_AshenMaster` & `M_Ashen_EmberGlow` (`tools/ue5_upgrade_ashen_master.py`):** Extended `M_AshenMaster` in-place with `UseWorldAlignedUV` (branchless triplanar), `AlbedoGain`, `MacroVariationStrength`, and 4 weathering layers (Moss/Vines, Frost/Rime, Torch Soot, Wet Plinth Dampness); created 14 Stage 2 Material Instances (biome stone/water + 7 calibrated emissives).
- **9-Piece Forma Modular Crypt Kit (`tools/forma/build_crypt_*.forma`, 0 Meshy tokens):** Watertight, weighted-normal Nanite kit (`SM_Crypt_DoorArch_01`, `Portcullis`, `Balustrade`, `VaultRib`, `WallSconce`, `CrystalThreshold`, `CrystalCore`, `CampBedroll`, `MonolithShard`) wired into `AAshenDungeonRoom`, `AAshenShrineActor`, and `/Game/Maps/L_MiniDungeon` (with Physical Highland Entrance Gatehouse, Volumetric Fog, Lumen GI/Reflections, and Dynamic NavMesh).
- **4-Band Dark Castle-Stone Contrast Pass & Permanent DX12 Visual QA Gate (`tools/verify_visuals.ps1`, `tools/ue5_verify_visuals.py`):** Fixed `MaterialExpressionIf` SM6 compile error, added lossless Nanite fallbacks (`tools/ue5_fix_nanite_fallback.py`), switched lights to `ELightUnits::Candelas` (`16–135 cd`) + clamped auto-exposure (`EV100 0.25–3.20`), and swapped flat ashlar for high-contrast Poly Haven CC0 castle stone (`T_Ashen_DungeonStoneWall_*` / `Trim_*`) + dark wet slate floor + smoked-soot ceiling.

### How It Was Verified
- `tools/run_checks.ps1` (`13/13` tests, `7.55s` build) + `tools/verify_visuals.ps1` (**ALL GATES PASS**, `0` SM6 errors, `0` Default Material fallbacks) + `flash` Visual QA **PASS**.
- **User Live PIE Visual Check (PASSED 2026-12-03):** Signed off Pillar 1 (`Modular Dungeon Dressing & Multi-Biome M_AshenMaster Weathering`).

---

## 2026-12-04 — Session 14: Stage 2 Pillar 2 — First-Person "Life in the Hands", MetaSounds & Niagara VFX

### What Changed
- **Weighty 60 FPS "Life in the Hands" Animations (`tools/blender/build_fp_pillar2_anims.py` → `/Game/Art/Animations/FP_Knight/`):** Authored `A_FP_Knight_Inspect` (`4.48s` `[H]`), `A_FP_Knight_IdleFidget` (`3.98s`), and `A_FP_Knight_ShieldBash` (`0.75s` H1/Push) + hit-confirm viewmodel micro-rattle.
- **Modular FP Sleeve C++ Seam (`AshenCharacter.h/.cpp`):** Built `EAshenFPSleeveStyle` seam defaulting to hero `SKM_FP_KnightArms`; non-plate gear sleeves deferred to Stage 3.
- **13 UE 5.8 MetaSounds & 6 Compiled Niagara VFX Systems:** Generated 8 local RTX 4080 `TangoFlux` `.wav` clips (`$0`), built 13 MetaSound Sources (`/Game/Audio/MetaSounds/MS_Ashen_*`) and 6 Niagara VFX Systems (`NS_Ashen_Sparks_Metal/Parry`, `Blood_Hit`, `GuardBreak_Shock`, 2-emitter `Brazier_Fire` & `Torch_Flame`).

### How It Was Verified
- `tools/run_checks.ps1`: **14/14** C++ Automation Tests passed; `tools/verify_visuals.ps1`: **ALL GATES PASSED** (`0` SM6 errors). **User Live PIE Sign-Off (PASSED 2026-12-04).**


---

## 2026-12-04 — Session 15: Stage 2 Pillar 3 — Floor 1 Native Monsters, Rival Climbers, Readable Parry Tells & Dynamic NavMesh AI

### What Changed
- Built C++ plumbing for 5 enemy roles (`Ash Hound`, `Highland Troll`, `Cairn Vault Guardian`, `Rival Knight`, `Rival Pyromancer`), `M_AshenCharacter` master, 20 MetaSounds, 8 Niagara VFX (`NS_Ashen_ParryTell_Glint`, `NS_Ashen_SoulShard_Burst`), Dynamic NavMesh parapet fix (`HasLowObstacleBetween`), and lethal Rival Class Soul-Shard drops (`[X]` absorption).
- **Post-Mortem Hold (`docs/PILLAR3_POSTMORTEM.md`):** Initial decimated monsters read like flat matte clay, dungeon floors read swamp-green, arches blew out off-white, Troll club impaled an open hand, and unapproved Rival headgear appeared. Triggered Golden Look-Dev overhaul.

### How It Was Verified
- `tools/run_checks.ps1`: **16/16** C++ tests passed. Held for visual overhaul.


---

## 2026-12-04 — Session 16: Golden Meshy Look-Dev Pipeline, Controlled UE 5.8 Studio & Workspace Codification

### What Changed
- Root-caused Pillar 3 clay look to undecimated High→Low baking (`2.85M → 22k` with flat normals/no AO) + albedo double-crush/clay tinting.
- Built repeatable 2-stage Golden Look-Dev pipeline (`tools/blender/bake_meshy_golden.py` GPU OptiX High→Low baker preserving Meshy UV charts + `tools/ue5_lookdev_studio.py` / `tools/run_lookdev_studio.ps1` Controlled Studio `/Game/Maps/L_LookDevStudio` with untainted `MI_Ashen_*`).
- Codified `.agents/rules/asset-discipline.md`, `.agents/rules/meshy-pbr-lookdev.md`, and `.agents/skills/ashen-lookdev-bake/SKILL.md`.

### How It Was Verified
- **Ash Hound** (`2.30M → 18k`, `0.00%` ray miss) and **Highland Troll** (`2.86M → 28k`, `0.00%` ray miss) passed Gate 1 + Gate 2 (`LOOKDEV_STUDIO_ALL_PASS`) + user sign-off.

---

## 2026-12-04 — Session 17: Overnight `L_MiniDungeon` Visual Cleanup, Golden Rigging/Dismemberment & FP 30-Bone Finger Audit

### What Changed
- **Rigging, Squeezed Fist, Heavy Maul & Local `$0` Dismemberment (`tools/blender/rig_and_dismember_golden.py`, `tools/blender/upgrade_vault_guardian_golden_rig.py`, `.agents/skills/ashen-rig-dismember/SKILL.md`):**
  - Ran user-approved Meshy auto-rigging + combat clips (`34` credits total; `2,961` remaining) on **Highland Troll** (28-bone Mixamo biped) and **Ash Hound** (40-bone quadruped), transferred weights onto Golden Baked meshes (`0.75–1.34 mm`, `0` unweighted verts), and upgraded **Vault Guardian** (`28k` Golden UV mesh preserving its existing skeleton & 8 anims, `$0`).
  - Upgraded `tools/forma/build_weapon_troll_maul.forma` (`208 cm` tall, `10.4 cm` grip, `56 cm` iron-bound spiked granite head), physically squeezed Troll's right fist flush onto the `r = 5.2 cm` shaft (`0` air gap, `RightHandMiddle4` locked across all clips), mounted via `weapon_r_socket` (`FRotator(32, 0, -90)`), and fixed Meshy `+Y` facing (`RoleMeshBaseYaw = -90°`) + `convert_rig_to_ue5_cm` `matrix_parent_inverse` Z-alignment + `EBoneTranslationRetargetingMode::Skeleton` lock on all 3 monster skeletons.
  - Extracted 4 watertight `$0` Golden-PBR severed debris chunks (`SM_HighlandTroll_SeveredHead/ArmR`, `SM_AshHound_SeveredHead/Tail`) and wired them into `AAshenEnemyCharacter::OnFatalBlowDismember()`.
- **`L_MiniDungeon` Visual Polish (`tools/ue5_overnight_polish.py`, `AshenDungeonRoom.cpp`, `AshenEnemyCharacter.cpp`):**
  - Restored `/Game/Maps/L_MiniDungeon` cleanly (removed 17 leaked Studio actors + added hard `SAFETY ABORT` map guard in `ue5_lookdev_studio.py`).
  - Eliminated swamp-green floor wash (`MossStrength=0.0`), chalky white walls/arches (`StoneTrim`/`CryptTrim_World` `AlbedoGain=0.28`, `ShrineExitTorchLight 64 → 30 cd`), Nanite sawtooth cluster spikes on 14 low-poly Forma architecture/prop meshes, tan plastic braziers, unapproved Rival headgear, and Rival Knight shield reflection blowout.
- **FP 30-Bone Finger-Control Audit (`tools/blender/audit_fp_finger_control.py`):** Confirmed `SKM_FP_KnightArms.fbx` has **`30/30` independently weighted phalanx bones**.

### How It Was Verified (and User Live PIE Critique — 2026-12-04)
- `tools/run_checks.ps1` (`16/16` C++ tests PASS) & `tools/verify_visuals.ps1` (`ALL GATES PASSED`) passed technically, **but User Live PIE Playtest FAILED sign-off** (exposing monochrome dungeon walls/floors, phantom shield drops & human-head dismemberment fallbacks needing a real Equipment System, Troll shoulder stretching & Mixamo walk, Ash Hound mid-air freeze, and overall Meshy anim quality).


---

## 2026-12-04 — Session 18: Reset to Isolated Building-Block Look-Dev — UE 5.8 Nanite Displacement & Floor 1 Survival Dungeon Kit (`L_DungeonGym_v2`)

### What Changed
- **Testing & Art-Direction Reset:** Paused `L_MiniDungeon` and monster batching to nail one small architectural unit at a time in isolated dual-lighting Kit Gyms (Neutral 6500K Studio + Real Dungeon Torchlight side-by-side with open signposted walkway and hard Windows save-lock + SM6 gates).
- **UE 5.8 Nanite Tessellation + 2-Layer Height-Weighted Decay (`Config/DefaultEngine.ini`, `tools/ue5_build_dungeon_gym.py`, `tools/ue5_build_dungeon_gym_v2.py`):**
  - Enabled `r.Nanite.AllowTessellation=1` & `r.Nanite.Tessellation=1`, built `/Game/Art/Materials/M_AshenDisplaced` and 2-layer `/Game/Art/Materials/DungeonDecay/M_AshenDisplacedBlend` (routed through `MakeMaterialAttributes` `Displacement`, `WPT_ExcludeAllShaderOffsets`, uncompressed `TC_GRAYSCALE` low-pass heightmaps, height-weighted wet-mud blending, and organic `0–115 cm` bottom-up water-wicking dampness).
  - Iterated cleanly through Gothic (`SM_Kit_WallBay_400`) → **Tavern Cellar / Frontier Keep Timber Kit** (saved intact in `/Game/Maps/L_KitGym`: `SM_Kit_TimberBay_400`, `SM_Kit_TimberPier_400`, `SM_Kit_SurvivalWallStone_400`, `SM_Kit_Floor_400`) → **Floor 1 Visceral Survival Dungeon Core Slice** (`/Game/Maps/L_DungeonGym_v2`): heavily fractured/eroded mud-swallowed flagstones (`T_Ashen_Dungeon_WornFloor_*`, `19%` cracks, `15%` sunken pits), crumbling 3D-displaced stacked slate walls, Blender Voronoi-sculpted wet bedrock outcrops (`SM_Dungeon_RockOutcrop_01`), sagging megalith buttress + iron ring (`SM_Dungeon_RuinButtress_01`), asymmetric wall collapse drifts (`SM_Dungeon_RubbleDrift_01`), and open-floor scattered rubble & tilted broken slabs (`SM_Dungeon_FloorRubble_01`, `SM_Dungeon_BrokenSlab_01`) under oppressive `2150K` single-torch (`22 cd`, `LightColor=(1,1,1)`) + cold subterranean Volumetric Fog lighting (`$0` Meshy credits).

### How It Was Verified
- `tools/run_dungeon_gym_v2.ps1`: **PASS** (`0` SM6 compile errors, `0` save errors, 4 full-res `1280×720` DX12 Lumen renders inspected directly in `Saved/QA/DungeonGymV2/`).
- **User Live PIE Sign-Off (PASSED 2026-12-04):** Confirmed `/Game/Maps/L_DungeonGym_v2` nails the dark, worn, hostile Floor 1 survival dungeon vibe (and saved `/Game/Maps/L_KitGym` tavern-cellar kit for future town/keep interiors).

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
- `tools/blender/sim_torch_fire_flipbook.py` + `tools/run_dungeon_gym_v6.ps1`: **PASS** (`0` SM6 / `0` save errors; directly verified both the 4-frame fluid motion strip `Saved/QA/TorchFireFlipbook_4frame_strip.png` and 5 DX12 Lumen shots in `Saved/QA/DungeonGymV6/` incl. front & side close-ups).


---

## 2026-12-04 — Session 20: Reusable `/Game/Maps/L_DungeonGym`, Method 2 4K Optical-Flow Torch Pipeline & Live In-Engine UE 5.8 `.mp4` QA

### What Changed
- **Map & Script Consolidation:** Deleted all 5 redundant `Content/Maps/L_DungeonGym_v2..v6.umap` maps and `tools/*_dungeon_gym_v2..v6.*` scripts, consolidating into **one canonical reusable `/Game/Maps/L_DungeonGym`** (`tools/ue5_build_dungeon_gym.py`, `tools/run_dungeon_gym.ps1` on `tools/lib/ue5_gym_common.py`).
- **Side-by-Side Evaluation → Standardized Method 2 (`AAshenTorchActor`):** Evaluated OpenVDB 3D SVT vs. 4K Optical-Flow side-by-side in PIE/DX12, removed the OpenVDB SVT experiment (blobby at `62×62×96` voxel res + GPU PageFault risk), and wired all 4 **Method 2** layers natively into `AAshenTorchActor` (`Source/AshenWorld/`): `SM_TorchFlame_4KQuad` (`T_Ashen_VFX_TorchFire_4K_8x8` 64-sample OptiX-denoised `512px/tile` `TC_BC7` + 2K pyramidal optical-flow `M_Ashen_TorchFire_OptFlow` zero-halo `BLEND_ADDITIVE` + `DepthFade`), `SM_TorchSmoke_Quad` (2K curling dark soot smoke), `SM_TorchHeatHaze_Quad` (upward-rippling `MP_REFRACTION` shimmer), and `NS_Ashen_Torch_Embers` + organic flickering light + crackle audio.
- **4-Part In-Engine Self-Iteration QA Suite (`AshenPillar2AssetBuilder`, `ue5_gym_common.py`, `qa_video_health.py`, `AshenWorldTests.cpp`, `run_pie_verify.ps1`):** Added skeletal anim ticking, synced split-screen `.mp4` reels, deterministic exposure/temporal-freeze JSON health gate, and real DX12 live-PIE scripted telemetry (`AshenPIE.LiveDungeonGymSmoke` — `97.4 FPS`, `17/17` C++ tests).


---

## 2026-12-04 — Session 21: Visual Baseline Gate 3 — Rival Knight Readability, Left-Greave Fix, Forged-Steel PBR & Cinematic 60 FPS Animation Polish (`/Game/Maps/L_DungeonGym`)

### What Changed
- Extended `StartSkeletalAnimLoop` & `AdvanceWorldForVideoCapture` to update modular `LeaderPose` armor slots and socketed weapons frame-for-frame in headless DX12 `.mp4` captures, and extended `AshenPIE.LiveDungeonGymSmoke` to assert Gate 3 enemy visuals.
- Fixed inverted face winding on mirrored left greave of `SKM_Rival_Greaves` & `SKM_Enemy_Swordsman`, calibrated `T_Ashen_EnemyKnight_ForgedSteel_D.png` + `MI_Ashen_RivalArmor`, and scaled enemy Heater Shield to `0.86x`.
- Locked UE 5.8 safety checkpoint (`1d38639`, tag `ue5.8-pre-5.9-backup`) and installed local `NVlabs/GEM-X` + SOMA v0.3.3 on RTX 4080 ahead of UE 5.9 migration.


---

## 2026-12-04 — Session 22: Phase 2A Complete — UE 5.9 Migration, Deep Tooling Audit & Segmented Phase 2A–2G Playbook
- Migrated `AshenSpire.uproject`, `Source/*.Target.cs` (`BuildSettingsVersion.V8`, `Unreal5_9`), and all 6 `tools/*.ps1` runners to `D:\UE5\UE_5.9`; enabled `Mutable`, `ChaosCloth`, `GraphDsl`, `ModelContextProtocol` + `AllToolsets`; disabled legacy 5.8-only `Plugins/EngineWire`. Verified `17/17` C++ tests + real DX12 live-PIE (`96.5 FPS`).

## 2026-12-04 — Session 23: Phase 2B COMPLETE — Floor 1 Color/Value Bible, Pure Torch-Only Darkness & Live PIE Look-Dev Panel (`/Game/Maps/L_DungeonGym`)
- Locked 2-Layer Floor 1 Color & Value Bible (`docs/COLOR_VALUE_BIBLE.md`, `Config/LookDev/Floor1_ArtDirection_Presets.json`) with pure torch-only subterranean darkness (removed fake blue fill bulb permanently) and built `[F6]`/`[L]` live PIE Slate Look-Dev Panel (`AAshenLookDevRig`). User PIE signed off (`18/18` C++ tests, `108.9 FPS` live-PIE).

---

## 2026-12-04 — Session 24: Phase 2C Option A Ready for PIE Sign-Off — Canonical UE5 Manny (`SK_Mannequin`), Native `IKRig` Mixamo 1H Sword & Shield, & Fail-Closed 5-Point Video Sanity Gate

### What Changed
- **Fail-Closed Pre-Handoff Animation & Visual Human-Sanity Gate (`.agents/rules/asset-discipline.md` Rule 6):**
  - Codified mandatory fail-closed 5-point visual sanity gate requiring direct frontier inspection of rendered UE 5.9 `.mp4` videos / dense 8–10 FPS strips before any handoff.
- **Canonical UE 5.9 Full-Finger Skeleton + Native `IKRig` Pipeline (`Content/Characters/Mannequins/`, `tools/ue5_retarget_mixamo_to_manny.py`, `AshenPillar2AssetBuilder.h/.cpp`):**
  - Mounted UE 5.9's canonical 89-bone `SK_Mannequin` (`SKM_Manny_Simple` / `SKM_Quinn_Simple`) + permanent rigid `weapon_r_socket` and `shield_l_socket`.
  - Retargeted 24 commercial 60 FPS Mixamo Pro Sword & Shield clips via native `IKRig` (`RTG_Mixamo_To_Manny`) into `/Game/Art/Animations/Manny_SwordShield/` and wired `AAshenEnemyCharacter` Rival Climbers.
- **Verification:** `18/18` C++ tests PASS, `run_dungeon_gym.ps1` PASS, `run_pie_verify.ps1` PASS (`86.2 FPS`).

---

## 2026-12-05 — Session 25: Step 1 Complete — Canonical MetaHuman Hero (`John AshenSpire`, 6'4" / 193 cm) & Dual-Mesh Player 1P/3P Camera Architecture

### What Changed
- **Locked Full Character, Modular Armor, Grounded Animation & Physicality Blueprint (`docs/ROADMAP.md`):**
  - Aligned on UE 5.9 **MetaHuman + `Mutable`** canonical base body, granular RPG slots, Dual-Mesh Player 1P/3P, 3-Layer Grounded Animation, and 4-Piece Physicality.
- **Enabled UE 5.9 Native Plugins & Built John AshenSpire (`AshenSpire.uproject`, `tools/ue5_create_john_ashenspire.py`, `tools/ue5_audit_and_prep_john.py`, `AshenPillar2AssetBuilder.h/.cpp`):**
  - Created `/Game/Characters/MetaHumans/MHC_JohnAshenSpire` (`193.0 cm` / 6'4", `342` bones with 30 fingers), `/Game/MetaHumans/Common/SK_Ashen_MetaHuman`, `/Game/MetaHumans/Common/PA_Ashen_MetaHuman`, and 20 RPG sockets.
- **Wired Dual-Mesh Player 1P/3P & Temporary Rival Mounting (`AshenCharacter.h/.cpp`, `AshenEnemyCharacter.cpp`, `AshenCombatTests.cpp`, `AshenWorldTests.cpp`):**
  - Mounted `MHC_JohnAshenSpire_FullBody` with 6'4" capsule, `[Tab]`/`[MMB]` 3P camera toggle with forced 1P snap on combat, and `AshenCombat.JohnAshenSpireDualMeshAndPerspective` test.
- **Verification:** `19/19` C++ tests PASS, `run_pie_verify.ps1` PASS.

---

## 2026-12-05 — Session 26: Phase 2C Step 2 Complete — Photorealistic MetaHuman Skin (`Body + Head`), 51 Retargeted Grounded Clips (`GameAnimationSample` + 1H Sword & Shield), & 30-Finger Hand Pose Layer

### What Changed
- **Real MetaHuman Core Data Skin & Split `Body + Head` (`tools/ue5_upgrade_john_skin.py`, `tools/ue5_setup_john_body_head_skin.py`):**
  - Switched `MHC_JohnAshenSpire` to `EDITABLE` skin mode and built `MI_JohnAshenSpire_Skin` + `MI_JohnAshenSpire_HeadSkin` (`MI_Body_Baked` parent with zero LOD grey pop), live iris shaders, teeth, and eyelashes on split `MHC_JohnAshenSpire_Body` + `MHC_JohnAshenSpire_Head`.
- **Native UE 5.9 `IKRig` Retargeting of 51 Optical Mocap Clips (`tools/ue5_retarget_gas_and_combat_to_john.py`):**
  - Migrated 29 curated UE 5.9 `GameAnimationSample` assets, built `IK_Ashen_MetaHuman` + `RTG_UEFN_To_AshenMetaHuman` + `RTG_Mixamo_To_AshenMetaHuman`, and retargeted **27 grounded locomotion/ragdoll clips** (including all 18 upright `M_Relaxed_*` loops) + **24 vetted 1H Sword & Shield combat clips** onto 6'4" `SK_Ashen_MetaHuman`.
- **Pure-C++ 8-Direction Locomotion & 30-Finger Hand Pose Layer (`AshenAnimInstance.h/.cpp`, `AshenCharacter.h/.cpp`, `AshenEnemyCharacter.h/.cpp`):**
  - Upgraded `UAshenAnimInstance` with `UpdateDirectionalLocomotion()`, layered 30-finger `EAshenHandPose` poses, free 360° 3P orbit + zoom, Level-1 Agility-scaled turn speed (`200°/s`), and 1P Turn-In-Place footwork.

### How It Was Verified
- Direct frontier visual inspection (`SkinV3`, 8-FPS strips, `FPFix`), `Config/DefaultEngine.ini` MetaHuman GPU skinning flags eliminating DX12 MMU Fault (`116.9 FPS`), `20/20` C++ tests PASS, and **User Live PIE Sign-Off PASSED (2026-12-05)**.

---

## 2026-12-05 — Session 27: Phase 2C Step 3 Initial Build & White-Light Audit (Superseded by Blind Visual Critic in Sessions 28–29)

### What Changed
- Built starter A/B armor assets (`SKM_Gear_Meshy_Gambeson_John`, `ROG_*`, `CO_Ashen_Hero_Base` Mutable object, `SM_Gear_StarterScabbard_01`), fixed UE 5.9 Chaos Cloth `UserSectionsData`, added `AshenPIE.WhiteLightCharacterAudit`, and verified `21/21` C++ tests.
- Left 5 open visual defects (plus 3 additional defects caught cold by the Session 28 Blind Visual Critic calibration); all tracked honestly in Sessions 28–29.

---

## 2026-12-05 — Session 28: Codified Unbiased Blind Adversarial Visual QA Gate & Live Calibration Benchmark

### What Changed
- Codified `.agents/rules/unbiased-visual-qa.md`, `.agents/skills/unbiased-visual-qa/SKILL.md`, and `tools/pipeline/prep_visual_audit.py` (`prep` neutral `SHOT_01..NN` + `2×` zoom grids + SHA-256 hashes; `verify` fail-closed `blockers=0` gate).
- Calibrated cold on Session 27 `Saved/QA/WhiteLight/` (13 shots, `FAIL | blockers=45 | minors=7`), catching 5/5 known defects plus 3 unlogged defects (mangled tiptoe boots, horizontal bare-chest UV seam, exposed bare-skin headless chest mound in 1P look-down).

---

## 2026-12-05 — Session 29: Step 3 Blocker-by-Blocker Sprint — Cloak Banked (`bCloak=false`), Option B Unified Mutable 1P Approved

### What Changed
- Fixed Mutable `GroupType` (`COGT_ONE_OR_NONE`), banked Cloak off (`bCloak = false` deferred to Phase 2D), added focused DX12 White-Light audit tests (`AshenPIE.WhiteLightShieldGlovesAudit`, `WhiteLight1PGripAudit`, `WhiteLightCloakAudit`), and recorded exact `SK_Ashen_MetaHuman` hand coordinates.
- Abandoned legacy `SKM_FP_KnightArms` in favor of **Option B — Unified Mutable 1P Arms/Gloves**, and paused `ShieldGlovesAudit` at the 2-iteration cap for architectural alignment.

---

## 2026-12-05 — Session 30: 5-Pillar Modular Equipment Foundation (Steps A & B) & MetaHuman Metacarpal Lock

### What Changed
- **Step A — 5-Pillar Plug-and-Play Modular Equipment Foundation (`docs/ASSET_SPEC.md` §5):**
  - Built canonical Master Male Mannequin (`tools/blender/build_master_mannequin.py` → `ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend`, 193 cm John body, 3 clearance shells `+4/+10/+18 mm`, 4 anatomical seam rings, 4 stress poses).
  - Unified all Grip Archetype sockets (`weapon_r_socket`, `shield_l_socket`, `shield_hand_l_socket`, `scabbard_hip_l`) into ONE Single Source of Truth (`tools/pipeline/socket_contract.json` v2 + `tools/ue5_apply_socket_contract.py`), removing the `0.86f` shield scale hack in `AshenCharacter.cpp`.
  - Added fast 4-second Blender fit gate (`tools/blender/verify_weapon_shield_fit.py`) using exact UE5↔Blender Y-conjugation (`F @ M_ue @ F`).
- **Root-Cause Bug Solved — MetaHuman Metacarpal Lock (`Source/AshenCombat/Private/AshenAnimInstance.cpp`):**
  - Locked all 16 `*_metacarpal*` + `*_metacarpal_slide*` bones to `RefBonePose` in `ApplyHandPoseLayer`, eliminating the 9–12 cm collapsed-knuckle retarget bug across all 24 `A_John_Combat_*` clips.
- **Step B — Option 1 Heater Shield & Forma Weapons:**
  - Rebuilt `SM_Shield_KnightHeater_01` (`tools/blender/build_knight_shield.py`) at 1:1 `46 × 70 cm` with sculpted central forged-iron handle + 1 smooth curved oiled-leather forearm strap; rebuilt seamless Forma `SM_Weapon_KnightLongsword_01` and `SM_Gear_StarterScabbard_01`.

### How It Was Verified
- `tools/run_checks.ps1`: **21/21 PASS**. Blind Visual Critic confirmed fingers no longer clip shield front boss, duplicate shield handle gone, and scabbard no longer stabs hanging hand; escalated remaining armor/wrist issues into Step C.

---

## 2026-12-05 — Session 31: ROG Purge, Rule 7 Codification, ONE Data-Driven Gear Pipeline & 2-Iteration Visual Escalation

*(Archived from `docs/DEVLOG.md` during v2.2 migration. Note: self-graded "Verified clean" visual notes in this entry predate AGENTS.md v2.2 and are not Hayden-approved.)*

### What Changed
- Codified Rule 7 and deleted 10 obsolete one-off scripts; gitignored `Content/ROG_Modular_Assets/` (687 MB).
- Built data-driven pipeline (`Config/Equipment/GearCatalog.json` → `tools/blender/onboard_gear.py` → `tools/ue5_sync_gear_catalog.py` → `/Game/Data/DT_AshenGear` → `CO_Ashen_Hero_Base`) and `Source/AshenCombat/Public/AshenGearTypes.h`.
- Built starter gauntlets, trousers, belt, trimmed `Meshy_Gambeson`, temporary `Starter_Boots`, free `docs/concept/concept_starter_boots_v1.jpg`, and exported `ArtSource/Characters/MasterRig/live_combat_pose.json`.
- Open visual blockers carried into the Roadmap Polish list (shield rear handle, crossguard seam/UVs, belt/scabbard clearance, cuff flare).

---

## 2026-12-05 — Session 32: Repo Diagnosis Reset — Commits 1–3 (Sole Socket Writer, Purge & Honest Gates, Unified 1P)

### What Changed
- **Commit 1 (`0da0b91`) — Sole Socket Writer, Hard Errors & Crate SFX:**
  - Verified live sockets on `MHC_JohnAshenSpire_Body` (`delta_cm = [0, 0, 0]` vs `socket_contract.json`) and confirmed `ABP_Body_PostProcess` is assigned on the base body mesh, while retargeted clips have `[0, 0, 0]` twist bone tracks (Commit 4 must verify whether Mutable's generated mesh preserves `ABP_Body_PostProcess`).
  - Consolidated all 21 sockets (`4` combat + `17` RPG accessory) into `tools/pipeline/socket_contract.json` + `tools/ue5_apply_socket_contract.py` (fail non-zero on error) and stripped conflicting socket writes from the 5 other John scripts.
  - Replaced silent fallbacks (Manny mesh fallback, raw `hand_r`/`lowerarm_l`/`pelvis` socket drops, Mutable setup failures, missing-mesh/world test skips) with explicit `Error` logs / test failures; removed leftover Rival `0.86f` shield scale; fixed `AshenDestructibleProp.cpp:41-42` MetaSound paths (`MS_Ashen_BlockThud`, `MS_Ashen_PostureBreak`).
- **Commit 2 (`896aea7`) — Repo Purge & Honest Gates (`-14,902` lines + 788 untracked ROG files):**
  - Hardened `tools/run_checks.ps1` (enforces exact count `21/21` and fails on automation warnings/errors), `tools/run_pie_verify.ps1` (clears stale outputs and validates `pie_telemetry.json` thresholds), and `tools/blender/ashen_normalize_qa.py` (blocks FBX export on `FAIL`).
  - Fixed two real engine warnings exposed by the stricter gate (`AshenGameMode` scaling a simulated ragdoll before respawn; `AshenLookDevRig` rotating a Stationary `DirectionalLight`), fixed flaky AI-feint RNG in `EnemyLiveBladeSweepAnd3DElevationGuard`, fixed stale 3-state `CycleChestAB` assumptions, and measured `player_moved_cm` strictly before tick-83 reach placement.
  - Deleted 6 theater QA scripts, 28 dead one-off UE5/Blender/Forma scripts, `Content/ROG_Modular_Assets/`, `Content/Art/Gear/StarterROG/`, dead ROG C++ paths, and bloated process docs; trimmed `AGENTS.md`, `.agents/rules/asset-discipline.md`, and `docs/ROADMAP.md`.
- **Commit 3 — 100% First-Person Unified John Body:**
  - Removed the free-roam 3P gameplay camera/boom/orbit/toggle (`[Tab]`/`[MMB]`), `EAshenFPSleeveStyle`, `FirstPersonArmsMesh`, `ViewmodelRoot`, and the `0.48`-scale `SKM_FP_KnightArms` / `0.86` shield hack from `AAshenCharacter`.
  - Unified `WeaponMeshComp` & `ShieldMeshComp` directly onto John's `GetMesh()` canonical sockets at `1.0` scale; `head` bone hides in 1P and unhides automatically for external cameras while arms/torso/legs remain visible.

### How It Was Verified
- `tools/run_checks.ps1`: **PASS** (`21/21` `-NullRHI` logic tests, `0` automation warnings/errors; proves C++ logic only, not visuals).
- `tools/run_pie_verify.ps1`: **PASS** (`64.8 FPS`, `163.9 cm` input movement, `mutable_active=true`, `lit_torches=2`, `crates_damaged=1`).

### Exact Next Step (Fresh Session)
- **Commit 4:** Re-parent shield grip to `shield_hand_l_socket`, verify whether Mutable preserves `ABP_Body_PostProcess` for forearm twist bones, wire John's `A_John_Combat_*` clips into `WeaponDataAsset` with proper per-weapon grips/IK (replacing the fixed curl table), and fix remaining starter gear geometry/UV issues.
- **Commit 5:** Strip tautology/pointer-only tests, add a rendered live-PIE mm-tolerance fit test, and make base body FBX/blend reproducible in VCS.

---

## 2026-12-06 — Session 33 (Claude, cloud lane): Planning Reset, Research, Proposals v2.2

### Changed
- Merged `gemini/proposals-v2-review` into `claude/elegant-brahmagupta-jjtxq6`; applied 4 Claude corrections → v2.2
  (`docs/proposals/`): tripwire for test/threshold changes is a CI changed-paths step, not `check_repo.py`; single-number
  grip thresholds (2.5 mm / 4.5 mm, Hayden to approve); LFS quota figure marked unverified; solo fast-track keeps
  status-word rules. Source files may stay on Hayden's PC if listed in `docs/ASSET_SOURCES.md`.
- Rewrote `docs/ROADMAP.md` around Hayden's decisions: non-commercial, co-op-ready (server-authoritative) from now on,
  no asset purchases, Milestones A (10 min of real combat) → B (dungeon diving + progression) → C (Floor 1) → D (scale-up
  generation). Old Commits 4–5 folded into A0 + a Polish list.
- Added research (web + code audit), file:line claims spot-checked by Claude:
  - `docs/research/ENEMY_AI_RESEARCH.md` — why AI feels bad: double windup scaling (`AshenEnemyCharacter.cpp:865` +
    `AshenCombatComponent.cpp:722`), strike sweep re-aims at target every frame (`AshenCombatComponent.cpp:1314-1321`),
    uncoordinated per-enemy cooldown attacks (`AshenAIController.cpp:603`), same-tick reactions. Plan: StateTree + C++
    tasks, server-side director with attack slots/tokens, no fairness cap for Rival Climbers.
  - `docs/research/DISMEMBERMENT_RESEARCH.md` — current gore is a killing-blow-only prototype with unseeded
    `FMath::RandBool()` (`AshenEnemyCharacter.cpp:1708`, desyncs in co-op) and silent null `LoadChunk` fallback
    (`:1710-1713`). Plan: Darktide-style authored zones, `UAshenGoreComponent` + pooled subsystem, replicated seed/mask.
  - `docs/research/GENERATION_TOOLING_RESEARCH.md` — agent↔UE/Blender, terrain, dungeon-flow (mission graphs), props.

### Checked
- Code claims above re-read at the cited lines. Nothing compiled or run (no UE in cloud lane).

### Not checked
- All research items tagged [UNVERIFIED] (several primary sites blocked from the cloud sandbox).
- Whether Unreal MCP / Blender MCP are actually connected on Hayden's PC (Gemini to confirm).

### Noticed, not touched
- `.agents/skills/ashen-rig-dismember/SKILL.md` is stale (names functions/scripts that don't exist) and Hayden rejected
  it; delete or rewrite as part of gore step 0.

### Enemy count per floor (Claude suggestion, for Hayden)
- Variety comes more from *roles mixed in encounters* than raw count. Suggest per floor: 3–4 enemy families, each with
  1–2 behaviour variants (e.g. goblin grunt / goblin spear-skirmisher / goblin shaman; wolf / alpha wolf; troll elite),
  1–2 Rival Climber archetypes, and a floor boss → roughly 8–10 distinct behaviours. Adjacent floors can reuse a family
  with new variants.

### Needs from Hayden
- Sign-off on proposals v2.2; goblin asset route; enemy-count target.

### Next step
- **Gemini (PC lane):** review v2.2 + ROADMAP + the three research docs on this branch; confirm MCP hookups; start A0.
- **Claude (cloud lane):** A1 AI timing fixes + telemetry in C++ (for Gemini to build), then `check_repo.py` + CI.

---

## 2026-12-06 — Gemini — Session 33 Review & Approved v2.2 / Roadmap Adoption (branch: `main`)

Status: Hayden-approved (process/roadmap adoption; no code or visual changes)

Changed:
- Merged `claude/elegant-brahmagupta-jjtxq6` + `docs/proposals/GEMINI_REVIEW_SESSION33.md` into `main`.
- `AGENTS.md`: adopted approved v2.2 + Hayden's doc-length (≤100–120 lines) and chat-brevity rule; archived `.agents/rules/*` to `docs/archive/agents_v1/`; deleted superseded `docs/proposals/AGENTS_v2_PROPOSAL.md`.
- `docs/ROADMAP.md`, `docs/CODEBASE_MAP.md`, `docs/proposals/INFRA_PROPOSAL.md`: recorded Hayden approvals (temporary per-floor enemy baseline, Meshy-with-preview goblin route), marked codebase map index-only, aligned `INFRA_PROPOSAL.md` (`A0`, `BLENDER_EXE`).

Checked (command → result):
- Local code + tooling inspection → UE `5.9.0` (CL `60738873`), Unreal MCP enabled in `.uproject` + Antigravity, Blender `5.2.1 LTS` installed (not on `PATH`, no Blender MCP); verified A1 `UAshenAnimInstance` montage gap and `Hit.BoneName` capsule-first bug in `GEMINI_REVIEW_SESSION33.md`.

Not checked:
- No UE compile or PIE run (docs/process adoption only).

Known problems / still broken:
- `UAshenAnimInstance` lacks Montage/Notify/CMC-root-motion support (see `GEMINI_REVIEW_SESSION33.md` for A1 vs A2/A3 split); `Hit.BoneName` hits Capsule first.

Needs from Hayden:
- Nothing right now.

Next step:
- **Gemini (PC lane):** Start A0 (shield on `shield_hand_l_socket`, Mutable `ABP_Body_PostProcess` check, wire `A_John_Combat_*` clips into `WeaponDataAsset`).
- **Claude (cloud lane):** Read `GEMINI_REVIEW_SESSION33.md`, build `check_repo.py` + CI + A1 C++ timing/flinch-lock/telemetry fixes.

---

## 2026-12-06 — Claude — A1 honest timing + poise (branch: claude/elegant-brahmagupta-jjtxq6, commits: ae0ac27..255ae25)

Status: Unverified (written in the cloud lane; NOT compiled, NOT run)

Changed:
- `AshenCombatComponent`: windup scaled once + floored by `TellLeadSeconds`; parry tell = fixed lead before Active;
  per-archetype poise (`bLightHitsFlinch`, flinch budget/window, `OnPoiseTriggered`); AI strike aim locked at Active;
  one hit per actor preferring a bone hit; `FAshenCombatTelemetry`.
- `AshenEnemyCharacter`: wave `AttackSpeedScale` no longer shortens windups; glint uses `IsInParryableTell()`; per-role
  tell/poise (troll/boss ignore lights, hound budget 3, rivals 2); flinch anim only when logic staggered.
- `AshenAIController`: reactive block after 0.20–0.34 s, facing-gated, +chance per recent flinch, guards during player
  combo recovery; poise → planned counter-attack; feints before the tell.
- Tests: reactive-block test asserts a 0.18–0.40 s delay (was same-tick); new `AshenCombat.AI.HonestTimingAndPoise`.

Checked: cold review by a second agent (1 compile blocker + 6 issues found, all fixed in 255ae25). Nothing compiled.

Not checked: compile; all 22 tests; PIE feel; whether `HitBoneName` is now non-None in PIE (mesh query collision).

FLAGGED for Reviewer + Hayden (test expectations): same-tick block assertion replaced; combo test timeout 3→5 s;
`run_checks.ps1` ExpectedCount 21→22.

Known problems: no telegraph timing from real clip timestamps yet (needs A2 montages); no shove/kick combo-breaker.

Needs from Hayden: nothing until Gemini has a build; then play the knight gauntlet — does light-spam still win?

Next step: Gemini builds + runs `tools/run_checks.ps1`, reports failures with output; then A0 continues.

---

## 2026-12-06 — Gemini — A0 Partial: Shield-Hand Socket, Mutable Twist Fix, John Combat Clips & Phase 1 Grip Gate (branch: `gemini/a0-character-readability`)

Status: Checked (mechanical checks passed; A0 remains open pending Hayden's 1P framing decision & PIE visual sign-off)

Changed:
- `AshenCharacter.cpp`, `AshenEnemyCharacter.cpp`, `socket_contract.json`, `SK_Ashen_MetaHuman.uasset`: attached shield to `shield_hand_l_socket` (`hand_l`, calibrated `[8.5, 0.3, -1.7] cm` via `ue5_apply_socket_contract.py`); added `grip_shapes` to `socket_contract.json`.
- `AshenEquipmentComponent.*`, `AshenAnimInstance.*`: verified Mutable inherits `ABP_Body_PostProcess_C`, added override safeguard + analytical forearm swing-twist distribution (`lowerarm_twist_01/02_l/r`); removed dead `SKM_FP_KnightArms` branch.
- `WeaponDataAsset.*`, `AshenCharacter.cpp`: wired all 10 combat anim slots to John's `A_John_Combat_*` clips; `PlayCompatibleBodyAnim()` now logs `Error` on skeleton mismatch.
- `AshenCombatTests.cpp` *(flagged for Reviewer + Hayden)*: updated 2 legacy assertions (`shield_l_socket` → `shield_hand_l_socket`, `A_FP_Knight_ShieldBash` → John clip) and added skeleton-compatibility checks across all 10 weapon clips.
- `AshenWorldTests.cpp`: added twist telemetry to `LiveDungeonGymSmoke` and new `AshenPIE.A0GripAndReadability` (Phase 1 grip SDF + 1cm/9cm fail self-test + 6 game-lighting PIE shots).

Checked (command → result):
- `tools/run_checks.ps1` → `[TESTS] PASS (21/21 logic tests succeeded, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.5, Moved=155.3cm, Mutable=True)` (`post_process_abp_active=true`, `max_forearm_twist_deg=23.47`)
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}` (`self_test_passed=true`, `1cm_delta=10.0mm`, `9cm_guard=-9.8mm`, `min_shield_mm=+1.0mm`, `shots=6/6`)

Not checked:
- 5–8 s PIE MP4 motion capture (deferred until 1P framing decision below); live Hayden PIE visual sign-off.

Known problems / still broken:
- **1P framing (hit 2-attempt cap):** `A_John_Combat_*` are 3P hip-level mocap clips, so sword & shield sit below the 1P eye camera (`01_1P_Idle_GameLight.png`, `02_1P_SlashMid_GameLight.png`). Attempt 2 (lowering camera + Euler upperarm lift) caused collar occlusion and was reverted.
- Phase 1 sword grip bone-capsule SDF reports `min_grip_mm=-16.9mm` on `pinky_02_r` (needs oval-grip / Phase 2 skinned-vertex calibration before gating).

Needs from Hayden:
- **1P framing choice:** (A) source/retarget true high-guard 1P-readable combat clips onto John's skeleton, OR (B) use camera-space 2-bone hand IK targets for 1P idle/block while blending to mocap for swings.

Next step:
- Execute Hayden's chosen 1P framing path, capture 5–8 s PIE MP4 + stills, and hand off for Hayden PIE sign-off to close A0.

---

## 2026-12-06 — Claude — Review of A0 + integration merge (branch: claude/elegant-brahmagupta-jjtxq6, commits: 6193440..HEAD)

Status: Unverified (review + merge only; nothing compiled)

Changed:
- Merged `gemini/a0-character-readability` into the Claude branch so A0 + A1 build together (code: no conflicts).
- `docs/proposals/CLAUDE_REVIEW_A0.md`: 4 Should-fix + 1 Nit on A0; 1P framing recommendation = C (data-driven,
  local-viewer-only 1P view layer now; high-guard clips later).

Not checked: compile of the merged branch; any A0 claim beyond reading the diff.

Needs from Hayden: nothing yet — later, pick guard height on screen from 2–3 stills.

Next step: Gemini builds the merged branch and runs the 22 tests (review doc §0).

---

---

## 2026-12-06 — Claude — A1 review fixes + INFRA #1–#2 repo checks   (branch: claude/elegant-brahmagupta-jjtxq6, commits: 5efb338..f3234f6)

Status: Checked (repo checks + CI) · Unverified (C++ fixes, run_checks.ps1 edits: need PC build)

Changed:
- `AshenAIController.cpp`, `AshenCombatComponent.cpp/.h`: Gemini A1 review fixes (stale reactive block after stagger; tell lead in phase time, re-armed on heavy promotion).
- `tools/AshenEnv.ps1`, `tools/ashen_paths.py` (new): only readers of `UE5_ROOT`, `BLENDER_EXE`, `ASHEN_LOCAL_AI_REPOS`; ~40 tools scripts now resolve repo paths from their own location.
- `tools/check_repo.py` + `tools/test_check_repo.py` (new): 6 repo invariants + self-test planting one violation per rule.
- `tools/expected_tests.txt` (new) + `tools/run_checks.ps1`: exact passed test names must match the list (was a hard-coded 22). **Judge change — needs Reviewer + Hayden.**
- `.github/workflows/repo-checks.yml` (new): self-test + check on every push; PRs touching tests/thresholds/checkers fail until labelled `test-change-approved`.
- `docs/ASSET_SOURCES.md` (new): 8 catalog source files that live only on Hayden's PC.

Checked (command → result):
- `python3 tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems` (failed with 8 catalog-ref problems before ASSET_SOURCES.md existed)
- GitHub Actions run 47596332761 @ f3234f6 → `check-repo success`, `judge-change-tripwire success` with 6 warning annotations.

Not checked:
- C++ fixes and every `.ps1` edit — no UE/pwsh in the cloud lane. `Path={...}` parsing of UE test lines in `run_checks.ps1` is assumed.
- Python tool scripts were only compiled, not run (need UE/Blender).

Known problems / still broken:
- `run_checks.ps1` and other runners now **require `UE5_ROOT`** (and Blender runners `BLENDER_EXE`); unset → clear error.

Needs from Hayden:
- Nothing. Judge changes (test-name matching, CI tripwire + `test-change-approved` label) Hayden-approved 2026-12-06.

Next step:
- Gemini: `setx UE5_ROOT <UE 5.9 folder>` once, rebuild, `tools/run_checks.ps1` → expect `22/22 … names match tools/expected_tests.txt`.
- Gemini (Hayden asked): PIE smoke FPS trend 116.9 → 97.4 → 86.2 → 64.8 → 67.5 → 60.5 across sessions. Check for a 60 Hz cap
  (vsync / `t.MaxFPS`), then one `tools/pipeline/profile_insights.py` capture in Standalone (not editor PIE): report avg/p95 ms and top 5 costs.

---

---

## 2026-12-06 — Gemini — PC Verify of Merged A0+A1+INFRA, ASSET_SOURCES & Standalone FPS Profile (branch: gemini/pc-verify-infra-a0-a1)

Status: Checked

Changed:
- Set persistent PC env vars (`setx UE5_ROOT "D:\UE5\UE_5.9"`, `setx BLENDER_EXE "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"`).
- `docs/ASSET_SOURCES.md`: filled in provenance for Meshy gambeson (`01a245b1-efc9-710f-acf9-045428de1d4b`), temp `ROG_Boots_Medium.fbx` (Fab `ROG_Modular_Assets`), and `Ashen_MasterMale_Mannequin.blend` (`build_master_mannequin.py` from UE5-exportable `MHC_JohnAshenSpire_Body.fbx`).
- `tools/pipeline/profile_insights.py`: fixed UE 5.9 `.rsp` unquoted paths + `Game Frames` steady-state event parsing (`avg/med/p95/p99`) + fail-closed gate on 0 frames/timers (was unconditionally returning `PASS` with `top_timers: []`).

Checked (command → result):
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`
- `tools/run_checks.ps1` → `[BUILD] PASS` | `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=62.2, Moved=162.7cm, Mutable=True)`
- `tools/pipeline/profile_insights.py` on Standalone `-game` 1920x1080 `L_DungeonGym` (RTX 4080, 3s warmup): default settings → `avg=8.06 ms (124.1 FPS), p95=10.08 ms` (`PASS`); `r.VSync 0; t.MaxFPS 0` → `avg=7.41 ms (135.0 FPS), p95=8.92 ms` (`PASS`); `--max-ms 5.0` → `FAIL` (exit 1). Steady GPU top 5 (`7.37 ms` GPU, `3.31 ms` GT work): ShadowDepths/VSM `1.63ms`, Lumen DiffuseIndirectAndAO `1.42ms`, PostProcessing/TSR `1.05ms`, ImageBasedVRS/CAS `0.94ms`, Nanite::DrawGeometry `0.74ms`.

Not checked:
- `AshenPIE.A0GripAndReadability` re-run on merged branch; Blender tool scripts under `BLENDER_EXE`; live Hayden PIE feel on A1.

Known problems / still broken:
- No 60 Hz cap or Standalone FPS regression (`124–135 FPS` steady); `run_pie_verify.ps1`'s `62.2 FPS` is Editor PIE overhead + `-NoTextureStreaming` + short warm-up/Chaos spike window.
- A0 1P framing + 4 Should-fix items from `CLAUDE_REVIEW_A0.md` remain open.

Needs from Hayden:
- Confirm merge of this verified branch to `main` (or approve starting A0 1P framing Option C directly from it).

Next step:
- Implement A0 1P view layer (`CLAUDE_REVIEW_A0.md` Option C) + 4 A0 Should-fix items and capture 2–3 guard-height stills for Hayden.

---

## 2026-12-05 — Claude — A0 1P sword framing vs VT2, attempts 2–3   (branch: claude/elegant-brahmagupta-jjtxq6, commits: 55a60b2..HEAD)

Status: Checked (metrics only; visual not Hayden-approved)

Changed:
- `WeaponDataAsset.h` `FAshen1PGuardPose`: back of fist to camera, blade upright at the right. Attempt 3 (Hayden-approved extra round):
  `RightBladeUpCam (-0.05,0.20,0.98)`, `RightBladeEdgeCam (0.45,0.88,-0.16)`, `RightHandIdleTargetCm (34,24,-15)`, elbow pole (5,22,-60).
  Attempt 1 (`2fcb1c2`, from my note) was edge-on and leaned across the view; correction in `CLAUDE_NOTE_1P_GRIP_PRESENTATION.md`.

Checked (command → result):
- `tools/run_checks.ps1 -SkipTests` → `[BUILD] PASS` / `Result: Succeeded`
- `UnrealEditor-Cmd … Automation RunTests AshenPIE.A0GripAndReadability` (1920x1080) → `Result={Fail}` (self-test, below); 8/8 shots.
- `[A0_1P_FRAME]` palm_facing_cam: Idle_Low `-0.29`, Idle_Mid `-0.33` (attempt 2: -0.44; attempt 1: +0.35); Block `-0.02`.
- `[A0_GRIP]` all clips → `min_grip_mm=-2.1 max_grip_mm=14.4 min_shield_mm=-0.8`.

Not checked:
- Hayden PIE look; 5–8 s MP4; full `run_checks.ps1` logic suite.

Known problems / still broken:
- Self-test fails: `1cm shield shift crosses 0mm (-0.8mm -> -5.5mm)` needs baseline >= 0; the ShieldGrip contact solve (`7d8fac3`)
  leaves -0.8 mm. Same failure in Gemini's 04:30 run before these attempts. Not touched (would weaken my own check).
- Vs VT2: our sword reads smaller/further away and thinner; blade exits the top-right corner, VT2 exits the right edge lower.
  Block pose not retuned (still leans inward). Tuning cap reached: no more number rounds.

Needs from Hayden:
- PIE look at idle. If still not VT2: authored 1P idle pose (Hayden in Control Rig; Claude preps the scene), or approve a tool.
- Shield self-test: loosen the shield squeeze, or approve a change to the check.

Next step:
- Per Hayden's call above.

---

## 2026-12-06 — Claude — A0 finger contact solve (squeeze the grip)   (branch: claude/elegant-brahmagupta-jjtxq6, merges gemini/a0-1p-framing @ da58083)

Status: Unverified

Hayden PIE (after Gemini's thumb/framing work): framing and thumb now OK; **only issue: fingers aren't squeezing the weapon.**

Changed:
- `AshenAnimInstance.cpp/.h`: SwordGrip/ShieldGrip index–pinky curls are solved per frame. Each joint is scanned from the authored curl
  −15° to +50° in 2.5° steps, proximal to distal, and keeps the first angle where the finger capsule touches the grip cylinder.
  Grip comes from `weapon_r_socket` / `shield_hand_l_socket`. Thumb uses the profile. A missing socket gives a warning and the fixed profile.
- `AshenWorldTests.cpp` (A0GripAndReadability): asserts runtime grip shapes == `socket_contract.json` and both contacts resolve;
  `max_grip_mm` / `max_shield_mm` now exclude the thumb so they mean "wrapping finger floats off the grip". **Measurement change, flagged.**

Checked (command → result):
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - … 22 listed tests, 0 problems`

Not checked:
- Compiles, tests, how it looks: needs a PC build. No gate on `max_grip_mm` yet (INFRA #3 proposed ≤ 4.5 mm; set it from the first real numbers).

Needs from Hayden:
- One PIE look at the right hand (idle + a swing) once Gemini has built it.

Next step:
- Gemini: build, run A0GripAndReadability, and report per-clip `min_grip_mm` / `max_grip_mm` before and after, plus a well-lit close-up of the right hand.
  If fingers clip into the hilt (`min_grip_mm` worse than −3.4), loosen `TightenDeg` or report it. Don't tune past 2 attempts.
