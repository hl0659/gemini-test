# Ashen Spire — Development Log Archive (Sessions 1–2)

> Historical entries archived from `docs/DEVLOG.md` to keep session-start context lean.
> Only read this file when investigating historical decisions.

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
