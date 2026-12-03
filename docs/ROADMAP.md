# Ashen Spire — Development Roadmap & Stage Tracker

> **Current Stage:** Stage 1 — Playable Skeleton (`[FEEL / GREYBOX]`)  
> **Production Model:** 4-Stage Onion-Layer Workflow (`Stage 1: Ugly Playable Skeleton` → `Stage 2: Vertical Slice Polish` → `Stage 3: Content Production` → `Stage 4: Shipping Polish`).  
> **Key Guardrail:** Do NOT spend time on visual/Blender/Meshy polish during `[FEEL / GREYBOX]` tasks. Log visual annoyances into the **Visual Parking Lot** at the bottom and address them in Stage 2. Stepping back in Stage 2 to retune weapon timings/weight once real visuals are in hand is expected and supported via DataAssets.

---

## Stage 0: Repo Bootstrap, C++ Foundation & Look-Dev Proof (COMPLETE)
- [x] Archive legacy Godot prototype, establish UE 5.8 `.gitignore`, docs, and clean C++ module skeletons (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`)
- [x] Verify UE 5.8 (`D:\UE5\UE_5.8`), EngineWire + Native MCP, Blender 5.2, Forma, local RTX 4080 audio/AI CLIs, and `tools/run_checks.ps1` (6/6 passing `AshenCombat` C++ automation tests)
- [x] Prove grounded photorealistic dark-fantasy visual bar (`M_AshenMaster`, `/Game/Maps/L_LookDevGallery`, modular Gothic kit, Forma Longsword, Meshy Heater Shield, `SKM_FP_KnightArms`, modular `SKM_Enemy_Swordsman`, `/Game/Maps/L_CombatGauntlet` combat gym)
- [x] Implement GAS 10-stat `UAshenAttributeSet`, swept blade traces, posture breaks, directional flinch, lethal ragdoll + dismemberment, and pure-C++ `UAshenAnimInstance`

---

## Stage 1: Playable Skeleton (`[FEEL / GREYBOX]` — ACTIVE)
*Goal: Prove a 5–10 minute slice of the real combat & dungeon loop is genuinely fun BEFORE any more visual polish, weapon inspects, or bespoke monster art. Keep design details flexible and playtest-driven.*

- [ ] **`[FEEL / GREYBOX]` Vermintide Branching Combo Graph & Flow Controls:**
  - Refactor `UWeaponDataAsset` into a data-driven **Combo State Graph** (`ComboNodes` with explicit `NextLightIndex` / `NextHeavyIndex` / `-1` reset edges + `PushAttack` entry node, per-node cleave/stagger/armor-pierce/hitstop/timing)
  - Refactor `AshenCombatComponent` & `AshenCharacter` from 4-vector Mordhau inputs to `LMB` Tap (Light Combo), `LMB` Hold (Heavy / Branching Heavy), `RMB` (Block / Timed Parry), `RMB+LMB` (Push / Shield Bash → Push-Attack), Sprint, and crisp Directional Dodge-Step
  - Update C++ automation tests (`AshenCombatTests.cpp`) to cover branching combos (`L→H`, `L→L→H`, intentional `-1` resets), Push-Attack, and Timed Parry
- [ ] **`[FEEL / GREYBOX]` Baseline C++ FP Kinesthetics Rig + Functional Combat Audio:**
  - Build reusable C++ procedural viewmodel spring layer (weapon-weighted mouse-turn sway/inertia, breathing idle drift, walk/strafe banking, sprint tuck, jump/land dip, hitstop, directional camera kick)
  - Generate fast functional combat & movement foley via `sfx_gen.py` (whoosh, flesh/armor hit, parry steel ring, shield bash thud, footsteps/land) so hits read crisply during playtests
- [ ] **`[FEEL / GREYBOX]` 4-Slot GAS Active Skill Framework (`Q`/`E` Main + `R` Subclass + `F` Combo):**
  - Build clean data-driven GAS ability-slot & cooldown architecture (`MainSkill1`, `MainSkill2`, `SubclassSkill`, `ComboSkill`) + minimal HUD cooldown indicators
  - Wire user-approved Knight draft/test skills (and optional test Subclass/Combo slot) to playtest skill cadence alongside weapon combos
- [ ] **`[FEEL / GREYBOX]` Rough Greybox Mini-Dungeon Loop:**
  - Build a short connected test space (Safe Camp/Shrine rest point → 3–4 rough corridors, doorways, stairs & chambers) so combat is tested in real dungeon geometry, not only a flat coliseum
  - Add 2–3 greybox enemy roles (e.g., fast pack swarmer proxy, heavy stagger-resistant brute proxy, plus existing rival climber) using fast proxy meshes—zero bespoke monster modeling yet
  - Wire a minimal **Push-or-Extract loop** (defeat encounters → earn basic loot/progression → extract to Shrine to bank/swap loadout, or push into a mini-boss room)
- [ ] **Stage 1 Fun Gate (User Playtest):** Play the ugly 5–10 minute loop end-to-end; iterate on feel, AI pressure, corridors, and skill cadence until it is genuinely fun to replay.

---

## Stage 2: Vertical Slice (`[VISUAL POLISH]` — Unlocked After Stage 1 Fun Gate)
*Goal: Elevate the proven 5–10 minute slice to target "Black Ops / Vermintide" look & feel, and freely step back to retune weapon timings/weight once real visuals are in hand.*

- [ ] **`[VISUAL POLISH]` First-Person "Life in the Hands" Craft Pass:**
  - Authored weapon inspect flourishes (`H`, e.g., clean sword twirl) and subtle living idle fidgets (left-arm shield comfort shift, grip adjustment)
  - Clean up any FP hand/animation/Visual Parking Lot items & retune weapon feel (windup, sway weight, hitstop, combo links) against final hero weapon meshes
  - Upgrade functional test audio to polished MetaSounds foley + Niagara sparks/blood/impact VFX
- [ ] **`[VISUAL POLISH]` Original *Ashen Spire* Monster Silhouettes (Survivors Only):**
  - Free concept art → user approval → Meshy `image_to_3d` → single-mesh auto-rig (`RigAnything` / archetype rig) + `pack_pbr.py` / `M_AshenMaster` for the Stage 1 enemy roles that survived the fun test
- [ ] **`[VISUAL POLISH]` Modular Gothic Mini-Dungeon Dressing:**
  - Replace greybox mini-dungeon rooms with modular Gothic architecture kit + Lumen lighting & atmosphere
- [ ] **`[FEEL → POLISH]` First Complete Main + Subclass + Combo Showcase & Sensory Proofs:**
  - Prove 1 full Main + Subclass + Combo Skill pairing + initial playtest-driven vertical proofs of `Sight`, `Hearing`, and `Perception`

---

## Stage 3: Floor 1 & Class Expansion (Content Production)
*Scale using the exact templates proven in Stage 2:*
- [ ] Floor 1 Overworld (Editor-authored Landscape + Partitioned PCG + World Partition) + 1 Hand-Crafted Starting Town POI (Level Instance, rest-point loadout bench, 1 visible settlement upgrade)
- [ ] Runtime Procedural Modular Dungeon Room-Tile Stitcher (seeded labyrinth using authored Gothic room modules)
- [ ] Additional Weapons & Classes/Subclasses/Fusions (built on the proven Combo Graph + 4-Slot GAS Skill framework)
- [ ] Floor 1 Boss, Ascent Objective & Seed/Delta Save Persistence

---

## Stage 4: Shipping Polish & Optimization
- [ ] Unreal Insights frame-pacing profile (`profile_insights.py` — lock 100–120+ FPS on RTX 4080, zero hitches)
- [ ] Full audio/VFX/UI polish, edge-case animation & clipping cleanup, balance pass

---

## Backlog / Deferred (Post-Vertical-Slice)
- Crime, theft, witness detection, reporting & bounties
- Deeper settlement civilization & economy simulation
- Floors 2–100 biome & PCG expansion

---

## Visual Parking Lot (Deferred Until Stage 2 `[VISUAL POLISH]`)
*Log any visual/animation annoyances noticed during Stage 1 `[FEEL / GREYBOX]` playtests here so they never derail a mechanics sprint:*
- *(Empty — ready for Stage 1 playtests)*
