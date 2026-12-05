# Ashen Spire — Development Roadmap & Stage Tracker

> **Current Stage:** Stage 2 — Vertical Slice (`[VISUAL POLISH]` — ACTIVE)  
> **Production Model:** 4-Stage Onion-Layer Workflow (`Stage 1: Ugly Playable Skeleton` → `Stage 2: Vertical Slice Polish` → `Stage 3: Content Production` → `Stage 4: Shipping Polish`).  
> **Key Guardrail:** Every hero asset entering Stage 2+ must pass the Normalization Gate (`docs/ASSET_SPEC.md`) and visual verification before entering a map. Stepping back to retune weapon timings/weight once real visuals are in hand is expected and supported via DataAssets.

---

## Stage 0: Repo Bootstrap, C++ Foundation & Look-Dev Proof (COMPLETE)
- [x] Archive legacy Godot prototype, establish UE 5.8 `.gitignore`, docs, and clean C++ module skeletons (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`)
- [x] Verify UE 5.8 (`D:\UE5\UE_5.8`), EngineWire + Native MCP, Blender 5.2, Forma, local RTX 4080 audio/AI CLIs, and `tools/run_checks.ps1` (6/6 passing `AshenCombat` C++ automation tests)
- [x] Prove grounded photorealistic dark-fantasy visual bar (`M_AshenMaster`, `/Game/Maps/L_LookDevGallery`, modular Gothic kit, Forma Longsword, Meshy Heater Shield, `SKM_FP_KnightArms`, modular `SKM_Enemy_Swordsman`, `/Game/Maps/L_CombatGauntlet` combat gym)
- [x] Implement GAS 10-stat `UAshenAttributeSet`, swept blade traces, posture breaks, directional flinch, lethal ragdoll + dismemberment, and pure-C++ `UAshenAnimInstance`

---

## Stage 1: Playable Skeleton (`[FEEL / GREYBOX]` — COMPLETE)
*Goal: Prove a 5–10 minute slice of the real combat & dungeon loop is genuinely fun BEFORE any more visual polish, weapon inspects, or bespoke monster art. Keep design details flexible and playtest-driven.*

- [x] **`[FEEL / GREYBOX]` Vermintide Branching Combo Graph & Flow Controls:**
  - Refactored `UWeaponDataAsset` into a data-driven **Combo State Graph** (`ComboNodes` with explicit `NextLightIndex` / `NextHeavyIndex` / `-1` reset edges + `Push` / `PushAttack` nodes, per-node cleave/stagger/armor-pierce/shield-ignore/hitstop/timing) implementing the **Vermintide 2 Sword & Shield** combo tree (`L1→L2→L3`, `H1 Bash→H2 Stab→H3 Sweep→-1 reset`, `L1→H2→L3`, `L2→H3`, `Push→Push-Attack→L3/H2`)
  - Refactored `AshenCombatComponent` & `AshenCharacter` from 4-vector Mordhau inputs to `LMB` Tap (Light Combo), `LMB` Hold (Heavy / Branching Heavy), `RMB` (Block-Cancel / Timed Parry), `RMB+LMB` (Shield Push → Hold `LMB` for Shield-Pierce Push-Attack), Sprint, and crisp Directional Dodge-Step
  - Updated C++ automation tests (`AshenCombatTests.cpp`) to cover branching combos (`L1→H2→L3`, `-1` reset, Hold promotion), Block-Cancel, Push-Attack + shield-ignore, and Timed Parry (7/7 passing)
- [x] **`[FEEL / GREYBOX]` Baseline C++ FP Kinesthetics Rig + Functional Combat Audio:**
  - Built reusable C++ second-order spring-damper procedural viewmodel layer (weapon-weighted mouse-turn sway/inertia, breathing idle drift, walk/strafe banking + footstep sync, real sprint weapon tuck + subtle FOV widen, jump lift / heavy landing dip, shield-bash forward punch, dodge bank, hitstop, directional camera kick)
  - Generated & imported 10 functional combat & movement foley clips via local RTX 4080 `TangoFlux` into `/Game/Audio/Combat/` (`SFX_Swing_Light/Heavy`, `SFX_Hit_Flesh/Armor`, `SFX_Parry_SteelRing`, `SFX_Block_ShieldThud`, `SFX_Shield_Bash`, `SFX_Posture_Break`, `SFX_Footstep_Stone`, `SFX_Dodge_Whoosh`) and wired directly into `UAshenCombatComponent` and `AAshenCharacter`
- [x] **`[FEEL / GREYBOX]` 4-Slot GAS Active Skill Framework (`Q`/`E` Main + `R` Subclass + `F` Combo) + Channel-to-Cast Seam:**
  - Built clean data-driven GAS ability-slot, swappable multi-skill class pool, and native GAS duration-GE cooldown architecture (`UAshenSkillDataAsset`, `UAshenSkillLoadoutDataAsset`, `UAshenSkillComponent`, `UAshenGameplayAbility`) + Mana bar & 4-slot HUD cooldown/charge/duration bar (`AAshenHUD`), plus `ChannelSpellbook` trigger-mode & Essence/Shape data seam for Unified Magic (`Pure Mage` / `Battlemage`)
  - Wired Stage 1 draft Knight + Elementalist test skills: `[Q]` Hold-to-Charge **Shield Charge Ram** (scales travel distance, speed, damage, posture shatter, and knockback with hold time), `[E]` **Devastating Overhead Cleave**, `[R]` **Blade Fireball** (sword-point flame-gathering windup → AoE fireball projectile), and `[F]` **Frost Aura** combo skill (pulsing chill slow + 25% incoming damage ward)
- [x] **`[FEEL / GREYBOX]` Rough Greybox Mini-Dungeon Loop (`AshenWorld` Modular Room-Stitcher v1 + Camp / Soul-Recovery / Crystal Threshold):**
  - Built deterministic seed-driven `AshenWorld` **Modular Room-Tile Stitcher v1** (`FAshenDungeonLayoutGenerator`, `AAshenDungeonRoom`, `AAshenShrineActor`, `AAshenDungeonBuilder`) stitching 5 greybox room archetypes (`CampEntrance`, `Corridor`, `Stairwell`, `CombatChamber` + optional side-branch treasury alcove, `BossVault`) with exact doorway openings, sealed dead-ends, walkable descending stairs, cover pillars, and Lumen torchlights in `/Game/Maps/L_MiniDungeon`
  - Added 4 greybox enemy roles (`PackSwarmer`, `RivalSwordsman`, `HeavyBrute`, `DungeonMiniBoss`) using fast scaled/tinted humanoid proxies + **Live Knockdown Ragdoll & `FPoseSnapshot` Get-Up Recovery** gated by force vs. mass/strength/posture-break resistance (wired into `[Q]` Shield Charge & `[R]` Fireball) + dungeon LOS aggro & pack ally alerting
  - Aligned the Stage 1 dungeon loop with `docs/WORLD_BIBLE.md`: physical **Camp Bedroll** rest point at the dungeon entrance (`[X]` Rest/Recover, `[V]` Swap Loadout), **no fast-travel shrines**, **zero gear decay**, **Wake-Where-You-Last-Slept Death Rollback** (silently tracking `TotalDeathCount`, inflicting temporary physical stat loss, and dropping a reclaimable **Fragmented Soul** at the death spot that grants an accelerated stat-recovery buff), plus an earned **Crystal Threshold** in the Boss Vault (`[X]`/`[N]` Underway transit to a fresh seeded dungeon)
- [x] **Stage 1 Fun Gate (User Playtest — PASSED 2026-12-03):** Playtested `/Game/Maps/L_MiniDungeon` end-to-end with Dungeon Stitcher v2 (2-story `SUNKEN ATRIUM`, 3D Jaquays loop, unlockable `ShortcutGate`, Injectable vignettes, Dynamic Runtime NavMesh), Level 1 deleveled baseline (`100 HP`, zero free combat regen), live Enemy→Player blade sweeps, and Camp/Death/Soul-Recovery loop — confirmed the bones of the game feel right and unlocked Stage 2.

---

## Stage 2: Vertical Slice (`[VISUAL POLISH]` — ACTIVE)
*Goal: Elevate the proven 5–10 minute slice to target "Black Ops / Vermintide" look & feel, and freely step back to retune weapon timings/weight once real visuals are in hand.*

- [x] **`[VISUAL POLISH]` First-Person "Life in the Hands" Craft Pass & Modular FP Sleeves (User Live PIE Check PASSED 2026-12-04):**
  - Built & tested the modular FP sleeve C++ swap seam (`EAshenFPSleeveStyle`, `SetFPSleeveStyle`, shared `SKM_FP_KnightArms_Skeleton`) defaulting to hero `SKM_FP_KnightArms` in Stage 2 (actual non-plate armor/cloth sleeve meshes deferred cleanly to Stage 3 gear production)
  - Authored & verified 3 new 60 FPS animations: weighty anatomical **`4.48s`** `[H]` Weapon Inspect (`A_FP_Knight_Inspect` flat-in/flat-out forearm supination + balance heft, matched with a `5s` TangoFlux inspect foley clip), calm **`3.98s`** `A_FP_Knight_IdleFidget`, and dedicated `A_FP_Knight_ShieldBash` for `H1`/Push + hit-confirm viewmodel micro-rattle & instant combat/movement cancel
  - Upgraded combat/movement/brazier audio to **13 UE 5.8 MetaSound Sources** (`/Game/Audio/MetaSounds/MS_Ashen_*` w/ multi-wave `TangoFlux` variations & pitch randomization) + **6 compiled Niagara VFX Systems** (`/Game/Art/VFX/NS_Ashen_*`: 2-emitter teardrop flame tongues + rising embers on braziers/sconces, vivid molten-gold spark bursts, grounded dark-crimson blood splashes, guard-break shock) — verified via **14/14** C++ tests + real DX12 Lumen `verify_visuals.ps1` **ALL GATES PASSED** (`0` SM6 errors) & **User Live PIE Sign-Off (2026-12-04)**
- [x] **`[VISUAL POLISH]` Floor 1 Modular Building Blocks — Core Survival Dungeon Slice (`L_DungeonGym_v2`, User Live PIE Sign-Off PASSED 2026-12-04):**
  - Paused `L_MiniDungeon` & enemy batching to reset testing to isolated dual-lighting Kit Gyms (Neutral 6500K Studio + Hostile Torchlight side-by-side, full-res DX12 Lumen inspection + quick PIE walk-up).
  - Enabled **UE 5.8 Nanite Tessellation** (`r.Nanite.AllowTessellation=1`, `r.Nanite.Tessellation=1`) and built `/Game/Art/Materials/DungeonDecay/M_AshenDisplacedBlend` (2-layer height-weighted Nanite displacement with wet mud encroachment + floor-up water-wicking dampness).
  - Authored & verified (`0` SM6 errors, `0` Meshy credits) the **Floor 1 Visceral Survival Dungeon Core Slice** in `/Game/Maps/L_DungeonGym_v2` (`SM_DungeonV2_Floor_400` heavily cracked/eroded mud-swallowed flagstones, `SM_DungeonV2_Wall_400` 3D-displaced crumbling stacked slate, `SM_DungeonV2_RockOutcrop_01` Voronoi-fractured wet bedrock, `SM_DungeonV2_RuinButtress_01` sagging megalith pier + iron ring, asymmetric `SM_DungeonV2_RubbleDrift_01` + open-floor `SM_DungeonV2_FloorRubble_01` & tilted `SM_DungeonV2_BrokenSlab_01`, under oppressive `2150K` single-torch + cold subterranean Volumetric Fog lighting).
  - Preserved the **Tavern Cellar / Frontier Keep Timber Kit** (`/Game/Maps/L_KitGym`: `SM_Kit_TimberBay_400`, `SM_Kit_TimberPier_400`, `SM_Kit_SurvivalWallStone_400`, `SM_Kit_Floor_400`) intact for Stage 3 town/outpost cellars.
  - **Gate 1 Enclosure (`L_DungeonGym_v3`, User Live PIE Sign-Off PASSED 2026-12-04):** Authored `SM_DungeonV3_Ceiling_400` (sagging fractured bedrock soffit + cracked transverse megalith vault rib, `MI_DungeonV3_CeilingBedrock`) & `SM_DungeonV3_DoorArch_400` (`74 cm` thick crumbling megalith portal + iron hinge pintles, `0` walkable obstructions) in `/Game/Maps/L_DungeonGym_v3` with enclosed chamber → portal → pitch-dark corridor + playable FP Knight spawn (preserving oppressive darkness to reward future `Perception` / darkvision).
  - **Gate 2 Non-Stone Baseline, 4K Optical-Flow Torch Fire, Destructible Physics Crates & In-Engine `.mp4` QA (`/Game/Maps/L_DungeonGym` — PASSED):** Consolidated all redundant `L_DungeonGym_v2..v6` maps/scripts into ONE canonical reusable `/Game/Maps/L_DungeonGym` (`tools/ue5_build_dungeon_gym.py` + `tools/run_dungeon_gym.ps1` on `tools/lib/ue5_gym_common.py`). Evaluated OpenVDB 3D SVT vs. 4K Optical-Flow side-by-side and standardized `AAshenTorchActor` cleanly on **Method 2**: 4K `8×8` (`512px/tile`, `TC_BC7`) OptiX-denoised Mantaflow flipbook + 2K uncompressed pyramidal optical-flow motion vectors (`M_Ashen_TorchFire_OptFlow`, zero-halo `BLEND_ADDITIVE` + `DepthFade`), 2K layered curling dark soot smoke (`M_Ashen_TorchSmoke_Layered`), upward-rippling heat-haze refraction (`M_Ashen_TorchHeatHaze`), GPU embers, and organic flickering light — alongside `AAshenDestructibleProp` Chaos-physics wooden crates. Added live headless UE 5.8 DX12 Lumen `.mp4` capture (`AdvanceWorldForVideoCapture` + `capture_video_clip`) so animated VFX/motion can be watched directly before PIE handoff.
  - **Gate 3 Character/Creature Visual Readability & Cinematic Animation Baseline (`/Game/Maps/L_DungeonGym`, `17/17` C++ tests + DX12 Lumen 6-Still & 3-Reel Split-Screen `.mp4` QA + `115.9 FPS` Live-PIE Telemetry PASS — ready for user PIE sign-off):** Integrated our grounded 184 cm **Rival Knight** (`AAshenEnemyCharacter`, `RivalSwordsman`) into Bay A (6500K neutral studio reference) and Bay B (live corridor duelist with `NavMeshBounds_DungeonGym` & LOS aggro). Fixed the inside-out left greave normals on `SKM_Rival_Greaves` & `SKM_Enemy_Swordsman` (`mean_ny: -0.102 → +0.102`), tone-calibrated forged gunmetal steel albedo (`T_Ashen_EnemyKnight_ForgedSteel_D`, eliminating chalky painted edge stripes and metal black-crush), proportioned enemy shield (`0.86×`), upgraded `AdvanceWorldForVideoCapture` to sync modular `LeaderPose` armor & socketed weapons, and re-authored all 8 Rival Knight 60 FPS animations (`tools/blender/polish_rival_knight_gate3.py`: athletic coiled `GUARD`, 4.00s living `A_Enemy_IdleGuard`, 1.20s heavy `A_Enemy_WalkCombat` 58 cm stride, and 1.60s martial *Oberhau* `A_Enemy_Overhead` with clear high-right Vom Tag hoist, 12f parry poise, forward step-lunge & diagonal cleave).
  - **Next Milestone After User Baseline Sign-Off:** Shared **Equipment / Gear System** (fixing dismemberment & shield-drop bugs cleanly) → isolated 1-creature-at-a-time rigging & cinematic animation rework (Highland Troll heavy slow weight, Ash Hound leap/pack fix, Vault Guardian).
- [ ] **`[VISUAL POLISH]` Floor-Native Monsters vs. Rival Climbers & Equipment/Rigging Revisit (Paused while Modular Kit completes):**
  - **C++ & Audio/VFX Plumbing Built (`16/16` tests PASS):** 5 enemy roles, 20 MetaSounds, 8 Niagara VFX, Dynamic NavMesh parapet fix, Rival `[X]` Soul-Shard drop hook, and FP 30-bone finger-control audit (`30/30` independent phalanx bones on `SKM_FP_KnightArms`).
  - **Remaining Live PIE Shortcomings to Tackle One-by-One After Modular Kit:**
    1. ~~**Monochromatic Flat Dungeon Walls & Floors**~~ → **Core Wall/Floor/Rubble Look SOLVED & Signed Off (`L_DungeonGym_v2`, 2026-12-04);** remaining pieces (Ceiling, Doorway Arch, Stairs) next.
    2. **Dismemberment & Death-Drop Bugs (Needs Real Equipment System):** Decapitating *any* enemy still spawns a human head, and *every* enemy drops a shield on death (hidden `ShieldMeshComp` still holds a static mesh). Needs a real shared **Equipment/Gear System**.
    3. **Highland Troll Rigging & Walk Failures:** Severe shoulder/arm skinning stretching during animations, and the Meshy Mixamo walk cycle looks ridiculous on a hunched brute.
    4. **Ash Hound Mid-Air Freeze & Pack Mismatch:** Wolves leap and hang paused in mid-air for seconds in front of the player, and the Meshy quadruped animation pack does not fit our hound model.
    5. **Boss & Overall Animation Pack Quality:** Revisit Vault Guardian & custom creature animation strategy honestly one creature at a time in isolated live UE5 motion gyms.
- [x] **`[VISUAL POLISH]` Modular Dungeon Dressing & Multi-Biome `M_AshenMaster` Weathering:**
  - Extended `M_AshenMaster` in-place with world-aligned box UVs (`UseWorldAlignedUV`), macro noise breakup, `AlbedoGain` sunlit-to-grim calibration, and multi-biome weathering layers (moss/vines, frost/rime, torch soot, wet plinth dampness) + upgraded `M_Ashen_EmberGlow` with `EmissiveIntensity`, pulse & Fresnel + created 14 calibrated Stage 2 MIs (including `MI_Ashen_SunlitLimestone`, `MI_Ashen_CryptMossStone`, `MI_Ashen_CryptFloor_Damp`, `MI_Ashen_CryptWall`, `MI_Ashen_SpireObsidian`, `MI_Ashen_CisternWater`, and colored emissives)
  - Authored, QA-verified (`9/9 PASS`), and Nanite-imported 9 Forma modular Gothic crypt assets (`SM_Crypt_DoorArch_01`, `SM_Crypt_Portcullis_01`, `SM_Crypt_Balustrade_01`, `SM_Crypt_VaultRib_01`, `SM_Crypt_WallSconce_01`, `SM_Crypt_CrystalThreshold_01`, `SM_Crypt_CrystalCore_01`, `SM_Crypt_CampBedroll_01`, `SM_Crypt_MonolithShard_01`, **0 Meshy tokens**)
  - Dressed `AAshenDungeonRoom` & `AAshenShrineActor` with Gothic wall bays, clustered piers, pointed doorway archivolts, vaulted ceiling ribs, carved Atrium balustrades, standing braziers, physical highland entrance portcullis facade + daylight shaft, Boss Vault Crystal Threshold altar, 4-band dark castle-stone contrast (`T_Ashen_DungeonStoneWall_*` / `T_Ashen_DungeonStoneTrim_*` + smoked-soot `MI_Ashen_CryptCeiling`), locked dark-fantasy EV100 exposure, and Volumetric Fog + Lumen GI/Reflections in `/Game/Maps/L_MiniDungeon` — **User Live PIE Visual Check PASSED (2026-12-03)** + permanent `tools/verify_visuals.ps1` DX12 Lumen QA gate established.
- [ ] **`[FEEL → POLISH]` Unified Magic (`Channel-to-Cast`), First Complete Main + Subclass + Combo Showcase & Sensory Proofs:**
  - Prove **Unified Magic & Channel-to-Cast** (Essence `D → S` + Delivery Shapes on a real `Battlemage` or `Pure Mage` subclass) alongside 1 full Main + Subclass + Combo pairing + initial playtest-driven vertical proofs of `Sight`, `Hearing`, and `Perception`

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
- ~~`AAshenAIController`: `bDirectBlocked` chest-height line trace (`+20 cm`) shoots over waist-high `56 cm` parapets and switches off Dynamic NavMesh too early~~ → **Resolved in Pillar 3** (`HasLowObstacleBetween` dual 24 cm & 54 cm traces + Dynamic Recast NavMesh priority).
- ~~**Enemy Attack Readability & Choppiness (User PIE Note 2026-12-04):** Current Stage 1 proxy enemy animations are choppy and hard to read for timed parries/blocks~~ → **Resolved in Pillar 3** (exact-length 60 FPS monster & rival clips with 9–12 frame anticipation holds + 3D `NS_Ashen_ParryTell_Glint` + `MS_Ashen_ParryGlint` audio/visual tells; pending user PIE sign-off).
