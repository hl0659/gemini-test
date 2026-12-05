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
*Goal: Elevate the proven 5–10 minute slice to target "Black Ops / Vermintide" look & feel across **one cohesive Floor 1 Highland Frontier art direction** (Overland + Village/Town + Subterranean Dungeon). Segmented into atomic, single-job Phases (`2A → 2G`) with explicit Entry/Exit Gates and fresh-chat handoffs.*

### Completed Foundation (Locked in UE 5.8, Backup Tag `ue5.8-pre-5.9-backup` @ `1d38639`)
- [x] **First-Person "Life in the Hands" Craft Pass & Modular FP Sleeves (User PIE PASSED 2026-12-04):** Modular FP sleeve C++ swap seam (`SKM_FP_KnightArms`, 30/30 finger bones), 60 FPS `[H]` Weapon Inspect / IdleFidget / ShieldBash, 20 MetaSounds, 8 Niagara VFX.
- [x] **Floor 1 Survival Dungeon Enclosure & Torch/Crate Baseline (`/Game/Maps/L_DungeonGym` — User PIE PASSED 2026-12-04):** UE Nanite Tessellation `M_AshenDisplacedBlend`, Voronoi/fractured floor/wall/ceiling/portal/rubble kit, standardized Method 2 4K Optical-Flow Mantaflow `AAshenTorchActor`, `AAshenDestructibleProp` Chaos wooden crates, Rival Knight left-greave/steel-PBR/shield readability fixes, and live DX12 `.mp4` + `AshenPIE.LiveDungeonGymSmoke` (`115.9 FPS`, `17/17` C++ tests).
- [x] **Modular Gothic Crypt Dressing & Multi-Biome `M_AshenMaster` (`/Game/Maps/L_MiniDungeon` — User PIE PASSED 2026-12-03):** 9 Forma Gothic architectural pieces, weathered MIs, and `L_KitGym` Timber-Stone Tavern Cellar kit preserved for village/town interiors.

---

### Active Segmented Phases (`2A → 2G`)

- [x] **Phase 2A — UE 5.9 Migration & Clean Boot (PASSED 2026-12-04):**
  - *Scope:* Upgraded `AshenSpire.uproject`, `Source/*.Target.cs` (`BuildSettingsVersion.V8`, `Unreal5_9`), and all 6 `tools/*.ps1` runners from `D:\UE5\UE_5.8` → `D:\UE5\UE_5.9`; enabled UE 5.9 production `Mutable` v1.8.0, `ChaosCloth`, and `GraphDsl` alongside native `ModelContextProtocol` + `AllToolsets`; disabled legacy 5.8-only `Plugins/EngineWire` (Cascade `Particles/*.h` removed in 5.9); fixed async Niagara VM compile race in `AshenCombatTests.cpp` (`NS->WaitForCompilationComplete()`).
  - *Exit Gate:* Cold UBT compile PASS + `run_checks.ps1` (**17/17 PASS**) + `run_pie_verify.ps1` live DX12 PIE smoke PASS (`96.5 FPS`, `lit_torches=2`, `enemies_valid_visuals=1`).

- [x] **Phase 2B — Floor 1 Art Direction Lock (2-Layer Color/Value Bible + PIE Look-Dev Panel — PASSED 2026-12-04):**
  - *Scope:* Locked the **2-Layer Floor 1 Color & Value Bible** (`docs/COLOR_VALUE_BIBLE.md` + `Config/LookDev/Floor1_ArtDirection_Presets.json` — Layer 1 global PBR albedo/roughness anchors + Strict Motivated-Lights-Only Rule: pure torch-only subterranean darkness with zero fake fill bulbs, tying shadow visibility to `Sight`/`Perception` in Phase 2F) + built the toggleable C++/Slate **PIE Look-Dev Slider Panel** (`[F6]`/`[L]`, `AAshenLookDevRig`, `Save JSON`, warps, AI freeze) inside `/Game/Maps/L_DungeonGym`.
  - *Note on Mood A (Overland / Village Dusk):* Presets & `[F6]` panel are wired and ready; final outdoor Mood A lighting sign-off is intentionally deferred until real exterior Floor 1 spaces exist (Phase 2G / Stage 3) so outdoor lighting is judged outdoors rather than inside a stone chamber.
  - *Exit Gate:* User PIE verified (`18/18` C++ tests PASS, `6/6` DX12 Lumen stills `gate_pass: true`, `108.9 FPS` real DX12 live-PIE PASS).

- [ ] **Phase 2C — Canonical MetaHuman Hero (`John AshenSpire`), Dual-Mesh 1P/3P & Grounded Animation Stack (STEP 3 POLISH — BLOCKER-BY-BLOCKER BLIND QA IN PROGRESS):**
  - *Locked Architecture (2026-12-05):* **UE 5.9 MetaHuman + `Mutable`** canonical base body (Male first, distinct feminine Female later; full muscle-group shaping + `Mutable` armor reshaping + exposed skin fidelity) shared by Player & Rivals; **Granular RPG Slots** (`Helm`, `Back/Cloak`, `Shoulders/Pauldrons`, `Chest`, `Hands/Gauntlets`, `Waist/Belt+HipCloth`, `Legs`, `Feet/Boots`, **10 Rings**, `L/R Earrings`, `L/R Bracelets`, `Amulet`, `Hip/Back Scabbards`, `Weapons/Shield`) with "larger piece owns the major joint" + conditional tuck; **Dual-Mesh Player** (full visible body looking down in 1P + `[Tab]`/`[MMB]` manual 3P toggle outside combat with smooth forced snap back to 1P on entering combat); **3-Layer Grounded Animation** (`UE 5.9 Game Anim Sample` 8-direction locomotion + curated grounded optical mocap / surgical `GEM-X` + layered 30-finger Hand Poses); **4-Piece Physicality** (Shoulder-Rest/Clearance Control Rig, Physical Hip/Back Scabbards, Proxy/LOD `Chaos Cloth`, On-Demand `PhysicsControl` Combat Hybrid).
  - *Step 1 Complete (2026-12-05 — User Sign-Off PASSED on John AshenSpire v3):* Enabled `MetaHumanCharacter`, `MetaHumanSDK`, `PhysicsControl`, and `PoseSearch` in `AshenSpire.uproject`; built & exported 6'4" (`193.0 cm`) natural square-shouldered muscular male `MHC_JohnAshenSpire` (`342` bones, all 30 individual fingers, `26/26` `SK_Mannequin` overlap, project-local `SK_Ashen_MetaHuman` + `PA_Ashen_MetaHuman` + all 20 RPG sockets); wired Dual-Mesh 1P/3P camera boom & forced 1P combat snap.
  - *Step 2 Complete (2026-12-05 — User PIE Sign-Off PASSED):* Enabled real **MetaHuman Core Data** photorealistic skin & live procedural iris shaders on split `MHC_JohnAshenSpire_Body` + `MHC_JohnAshenSpire_Head` (plus required 16-bit bone / unlimited influences / SkinCache flags in `DefaultEngine.ini`, jumping DX12 live-PIE to `116.9 FPS`); synced user's refined `MHC_JohnAshenSpire` sculpt (`tools/ue5_sync_john_from_mhc.py`); retargeted **69 optical mocap clips** natively onto 6'4" `SK_Ashen_MetaHuman` (`A_John_Neutral_Stand_Idle_Loop` heroic idle + 18 upright `A_John_Relaxed_*` 8-dir Walk/Run/Sprint loops + `Turn_090_L/R` + Ragdoll Get-Ups + 24 vetted 1H Sword & Shield combat clips); upgraded `UAshenAnimInstance` with **8-direction locomotion crossfading** + **30-Finger Hand Pose layer** (`RelaxedOpen`, `FistClosed`, `SwordGrip`, `ShieldGrip`, `CastOpen`); fixed 1P look-down collarbone seam (`Camera X=+10`, `Body X=-7`, `Head` visible with only `head` bone hidden); added **3P Free 360° Orbit + Scroll Zoom** and **Agility-scaled grounded turning (`200°/s` at Level 1 `AGI=10`) + 1P Turn-In-Place footwork**. `20/20` C++ tests PASS + User Live PIE PASSED.
  - *Step 3 IN PROGRESS — ONE REPEATABLE DATA-DRIVEN PIPELINE BUILT & ROG PURGED (2026-12-05); PAUSED AT 2-ITERATION BLIND CRITIC ESCALATION ON SHIELD/SWORD/SCABBARD CLOSE-UPS:*
    - **What IS working (verified):** Fail-closed **Unbiased Blind Visual QA Gate** (`.agents/rules/unbiased-visual-qa.md` + `tools/pipeline/prep_visual_audit.py`), **Rule 7 ("Zero Band-Aids & One Repeatable Pipeline Only")** codified with 10 obsolete scripts deleted & `Content/ROG_Modular_Assets/` purged/gitignored, **5-Pillar Modular Foundation** (`Ashen_MasterMale_Mannequin.blend`, `tools/pipeline/socket_contract.json` v2 + `tools/ue5_apply_socket_contract.py`), **ONE canonical data-driven pipeline** (`Config/Equipment/GearCatalog.json` → `tools/blender/onboard_gear.py` → `tools/ue5_sync_gear_catalog.py` → `/Game/Data/DT_AshenGear` → multi-material `CO_Ashen_Hero_Base` compiling with **0 warnings**), **MetaHuman Metacarpal Lock** in `AshenAnimInstance.cpp`, native Master-Mannequin **Constructed Leather Gauntlets** (`Starter_Gloves`) + **Tailored Dark-Brown Wool Trousers** (`Starter_Trousers`) + contoured leather `Starter_Belt` + collar-raised/sleeve-trimmed `Meshy_Gambeson`, free Starter Boots concept (`docs/concept/concept_starter_boots_v1.jpg`, 0 tokens spent), and **21/21** C++ automation tests PASS (`tools/run_checks.ps1`).
    - **Blocker Status List (Every item MUST pass Blind Critic `blockers=0` before PIE handoff):**
      1. ~~**Cloak**~~ → **BANKED `bCloak = false` (User Approved 2026-12-05):** Deferred to Phase 2D hero cloak.
      2. ~~**ROG Purge & Data-Driven `DT_AshenGear` Mutable Pipeline**~~ → **DONE (2026-12-05):** All `ROG_*` options removed from `GearCatalog.json` and C++; 5 clean slots (`Meshy_Gambeson`, `Starter_Trousers`, `Starter_Boots`, `Starter_Gloves`, `Starter_Belt`) compile with 0 Mutable warnings.
      3. **Shield Rear Handle/Rim, Longsword Crossguard/UVs, Scabbard/Belt Flush Fit (`AshenPIE.WhiteLightShieldGlovesAudit` — ACTIVE, PAUSED AT 2-ITERATION ESCALATION):**
         - Replace Meshy shield's low-poly baked rear handle with a clean smooth forged-iron + leather-wrapped handle (`12 cm` clearance behind rim) + tighten gauntlet cuff flare (`2.2 → 1.4 cm`) and lift wrist buckle `+2.5 mm`.
         - Make Forma Longsword crossguard a pure single loft (remove `_blade_seat`), fix planar metal UVs, and back `weapon_r_socket` `1.5 cm` lower on leather grip.
         - Add `+3 mm` waist belt clearance and move `scabbard_hip_l` `2 cm` outer-lateral with a closed leather belt loop.
         - *(Optional — awaiting user 35-token approval):* Generate sculpted leather boots from `docs/concept/concept_starter_boots_v1.jpg` and swap into `GearCatalog.json` via 1-line `rigid_boots` onboarding.
      4. **Option B Unified Mutable 1P Arms/Gloves + 1P Look-Down Occlusion (NEXT AFTER #3):** Wire John's live Mutable arms/gloves (`A_John_Combat_*`) into 1P (replacing legacy `SKM_FP_KnightArms`), add clean 1P Head+UpperNeck visibility culling (fixing `WhiteLight` `13` bare-skin chest mound), fix bare-chest horizontal UV seam (`WhiteLight` `04`), and pass full `AshenPIE.WhiteLightCharacterAudit` (`prep_visual_audit.py verify` `blockers=0`) + `run_checks.ps1` + `run_pie_verify.ps1`.
  - *Exact Next Steps:* Await user go-ahead on the 3-item Structural Fix Pass (+ optional 35-token Meshy Boots approval) → clear `WhiteLightShieldGlovesAudit` (`blockers=0`) → wire Option B Unified Mutable 1P → clear full `WhiteLightCharacterAudit` (`blockers=0`) before PIE handoff.

- [ ] **Phase 2D — Shared Modular Equipment System (`UE 5.9 Mutable` + Chaos Cloth):**
  - *Scope:* Replace whole-character "statue" armor/drops with **1 canonical base body + standalone fitted gear pieces** on UE 5.9 **`Mutable` v1.8.0** (hidden-skin culling, conditional garment push-in, 1-draw-call runtime merge) + **Chaos Cloth** masks + leg-coupled scabbards. Fix remaining death-drop (hidden shield drop) & dismemberment (human-head-on-monster) bugs cleanly.
  - *Out of Scope:* Large Stage 3 gear catalog (prove with Player + Rival Knight shared gear pieces only).
  - *Exit Gate:* Live equip/swap/drop + dismemberment C++ tests PASS + zero clipping in live PIE.

- [ ] **Phase 2E — 1-Creature-at-a-Time Monster Rework (`video2rig` / Clean Animated Base):**
  - *Scope:* Rework each Floor 1 monster one at a time in isolated `/Game/Maps/L_DungeonGym` motion tests using **`canitcode/video2rig`** (or clean CC-BY/Fab animated base conformed to our Color Bible): (1) **Ash Hound** (fix mid-air leap freeze + quadruped motion), (2) **Highland Troll** (fix shoulder skinning + heavy hunched walk/slam), (3) **Cairn Vault Guardian** (boss presence + readable combos).
  - *Exit Gate:* Individual user PIE sign-off on each creature before starting the next.

- [ ] **Phase 2F — Unified Magic (`Channel-to-Cast`) & Sensory Proofs (`Sight` / `Hearing` / `Perception`):**
  - *Scope:* Prove **Unified Magic & Channel-to-Cast** (Essence `D → S` + Delivery Shapes on a real `Battlemage` or `Pure Mage` subclass) alongside 1 complete Main + Subclass + Combo pairing + playtest-driven vertical proofs of `Sight`, `Hearing`, and `Perception` (rewarding darkvision/lantern awareness in our oppressive dungeon darkness).
  - *Exit Gate:* C++ automation tests + live PIE feel sign-off.

- [ ] **Phase 2G — Floor 1 Vertical Slice Assembly (Cohesive Highland Frontier):**
  - *Scope:* Assemble the playable 5–10 minute Vertical Slice tying together the locked Highland Frontier Overland + Village/Town rest hub + Modular Dungeon run with proven animations, `Mutable` gear, reworked monsters, and magic/sensory loops.
  - *Exit Gate:* End-to-end live PIE playthrough sign-off (unlocking Stage 3 content scaling).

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
