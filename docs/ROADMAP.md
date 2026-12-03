# Ashen Spire — Development Roadmap & Progress Tracker

> **Current Phase:** Milestone 1 — Combat Gauntlet & Look-Dev Proof (Knight Only)  
> **Active Class Focus:** Knight (First & only class until Combat Gauntlet + Look-Dev are proven fun)

---

## Milestone 0: Repo Reset, Docs & UE 5.8 Bootstrap (COMPLETE)
- [x] Archive/clear legacy Godot prototype from `e:\AshenSpire`
- [x] Establish UE 5.8 `.gitignore` and persistent in-repo docs (`AGENTS.md`, `TECH_BLUEPRINT.md`, `DESIGN_BIBLE.md`, `ASSET_SPEC.md`, `ROADMAP.md`, `DEVLOG.md`)
- [x] Verify local UE 5.8 installation (`D:\UE5\UE_5.8`) and built-in plugins (`ModelContextProtocol`, `AllToolsets`, `GameplayAbilities`, `PCG`, `StateTree`, `PythonScriptPlugin`)
- [x] Bootstrap fresh `AshenSpire.uproject` + C++ module skeletons (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`) and verify clean UBT compile
- [x] Confirm UE 5.8 Native MCP server connection (`http://localhost:8000/mcp`)
- [x] Build **Art Style / Look-Dev Proof** first: **Blender 5.2 Normalization & Turnaround Gate** + **UE5 Look-Dev Gallery Map** + **Elden Ring × Dishonored Master Material** + 1 Hero Architectural Bay & Hero Gothic Furniture Piece (proving non-low-poly quality before full combat coding)

---

## Milestone 1: Combat Gauntlet & Look-Dev Proof (Knight Only)
*Goal: Prove that First-Person Knight combat feels heavy, lethal, readable, and genuinely fun, and that our grounded photorealistic dark-fantasy look-dev holds up.*
- [x] Build **Master Material (`M_AshenMaster`)** (stone, timber, iron, world-space dampness/grime grounding, ARM PBR) & validate with 1 hero gothic furniture piece (redemption pew!) + architectural bay in Look-Dev Gallery (`/Game/Maps/L_LookDevGallery`)
- [x] Implement `UAshenAttributeSet` (all 10 stats + HP/Stamina/Mana/Posture/Regen) in GAS
- [x] Implement First-Person Character (`AAshenCharacter`) + Anti-Clipping Viewmodel + EnhancedInput **Pure-Mouse 4-Vector Combat** (`LMB` Slash/Heavy following live chevron, `Wheel Up`/Thumb 1 Thrust, `Wheel Down`/Thumb 2 Overhead, `RMB` Timed Parry/Block, `MMB` Feint; `C` Kick, `Left Alt` Dodge-Step; keyboard `Q/E/1-5` reserved for Skills & Senses)
- [ ] **Polish First-Person Knight Animations (Active — Video-Review Loop):** Iterate via headless split-screen `60 FPS` `.mp4` Motion Review Gate (or real mocap retarget from Paragon: Greystone / Mixamo) to achieve extended arm reach, natural non-upright combat posture, and wide sweeping arcs before locking Knight feel
- [ ] Implement `UWeaponDataAsset` (Knight Longsword + Shield + 60 FPS anim sync implemented; remaining: directional enemy flinch, posture break, lethal ragdoll + dismemberment)
- [ ] Build **Combat Gauntlet Map** (`/Game/Maps/L_CombatGauntlet` Coliseum Arena built & NavMesh-ready) with 2 distinct enemy archetypes:
  - [ ] Humanoid Swordsman (StateTree AI: directional attacks, guard, clash/chamber, parryable tells)
  - [ ] Predator / Armored Beast (lunges/weak-point positioning, non-humanoid combat rhythm)
- [ ] Implement 1 vertical proof of each Sensory Stat in FP:
  - [ ] **Sight:** Toggleable zoom + darkvision / subtle Custom-Depth rim highlight
  - [ ] **Hearing:** `UAISense_Hearing` acoustic ripple / toggleable diegetic proximity radar
  - [ ] **Perception:** Extended parry window + deterministic unseen-threat danger-sense
- [ ] Profile frame pacing in **Unreal Insights** (target locked 100–120+ FPS on 4080, zero hitches)

---

## Milestone 2: Floor 1 Vertical Slice (SAO × Daggerfall Region)
*Goal: Prove the Expedition Loop inside one rich, high-craft floor before scaling.*
- [ ] Build Floor 1 Overworld (Editor-authored Landscape + Partitioned PCG + World Partition + *Elden Ring* vistas/color grading)
- [ ] Build 1 Hand-Crafted Starting Town POI (Level Instance, rest-point loadout bench, 1 visible settlement upgrade)
- [ ] Build Runtime Procedural Modular Dungeon Room-Tile Stitcher (seeded labyrinth using high-craft authored rooms)
- [ ] Add Floor 1 Boss & Ascent Objective + Seed/Delta Save Persistence
- [ ] Prove systemic progression (stat milestones + 1 iconic Capstone like *Paragon of Physical Will* regen test)

---

## Milestone 3: Class Expansion (One-by-One Through the Gauntlet)
*Each class must pass the Combat Gauntlet fun-test before graduating into Floor 1:*
- [ ] **Duelist** (precision ripostes, fast thrusts, shared swordsmanship carryover)
- [ ] **Thief** (Dual Dagger `Dexterity` flurry cadence, stealth vs. Hearing/Perception contest)
- [ ] **Elementalist** (directional spell shaping, Timed Ward-Parry, zone control)
- [ ] **Mystic** (spatial blink/swap, positioning mastery)
- [ ] **Class Acquisition & Fusions** (stealing classes from rival climbers + first fused archetype, e.g., *Knight + Thief = Bar Brawler*)

---

## Backlog / Deferred (Post-Vertical-Slice)
- Crime, theft, witness detection, reporting & bounties
- Deeper settlement civilization & economy simulation
- Floors 2–100 biome & PCG expansion
