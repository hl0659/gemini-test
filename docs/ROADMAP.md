# Ashen Spire — Ground-Truth Roadmap

> **Current Focus:** Foundation Hardening & Clean First-Person Character Architecture (UE 5.9)
> **Visual Gate:** User's own eyes in live UE 5.9 PIE. Automated tests verify logic and deterministic telemetry only.

---

## What Genuinely Works Today (Verified in UE 5.9)
- **Core C++ Combat & GAS Logic (`AshenCombat`):** Vermintide-style branching combo graph (`UWeaponDataAsset`), parry/clash/block/riposte, directional dodge, swept blade traces, 4-slot GAS active skill framework + cooldowns, knockdown ragdoll thresholds, destructible Chaos crates (now with fixed MetaSound paths).
- **Core Dungeon Loop Logic (`AshenWorld`):** Deterministic non-overlapping room-tile stitcher (`FAshenDungeonLayoutGenerator`), Camp Bedroll rest point, death rollback + Fragmented Soul recovery, Crystal Threshold transit, and Floor 1 Look-Dev preset rig (`AAshenLookDevRig`).
- **UE 5.9 Foundation:** Clean UE 5.9 build (`D:\UE5\UE_5.9`), `Mutable` v1.8.0 + `MetaHumanCharacter` + `ChaosCloth` enabled, `/Game/Maps/L_DungeonGym` enclosure + Mantaflow torch baseline, and `MHC_JohnAshenSpire_Body` + `MHC_JohnAshenSpire_Head` with 69 retargeted mocap clips.
- **Canonical Pipelines (Cleaned):**
  - Sole socket writer: `tools/pipeline/socket_contract.json` + `tools/ue5_apply_socket_contract.py` (21/21 sockets).
  - Data-driven gear table: `Config/Equipment/GearCatalog.json` → `/Game/Data/DT_AshenGear` → `CO_Ashen_Hero_Base`.
  - *(Known temporary dependency: `Starter_Boots` still builds from `ArtSource/ROG_Starter/RawFBX/ROG_Boots_Medium.fbx` until replaced.)*

---

## Active Reset & Fix Plan (Small Bisectable Commits)

- [x] **Commit 1 — Sole Socket Writer, Hard Errors, Crate SFX (`0da0b91`):**
  - Verified live sockets + `ABP_Body_PostProcess` on `MHC_JohnAshenSpire_Body` (noted retargeted clips have zero twist tracks, so Mutable post-process inheritance must be checked in Commit 4).
  - Made `socket_contract.json` + `ue5_apply_socket_contract.py` the sole socket writer; killed silent Manny/raw-bone/missing-world fallbacks; removed leftover Rival `0.86` shield scale; fixed `AshenDestructibleProp` MetaSound paths.
- [x] **Commit 2 — Repo Purge & Honest Gates:**
  - Hardened `run_checks.ps1` (expected test count + fail on automation warnings/errors), `run_pie_verify.ps1` (real JSON threshold checks + stale file cleanup), and `ashen_normalize_qa.py` (block FBX export on FAIL).
  - Fixed stale 3-state `CycleChestAB` and teleport-satisfied movement check in `AshenWorldTests.cpp`.
  - Purged theater QA scripts, 36 dead one-off scripts, `Content/ROG_Modular_Assets/`, `Content/Art/Gear/StarterROG/`, dead ROG C++ paths, and bloated process rules.
- [x] **Commit 3 — 100% First-Person Unified John Body (No 3P Gameplay Camera):**
  - Removed the free-roam 3P gameplay camera/boom/orbit/toggle (`[Tab]`/`[MMB]`) and deleted the legacy `0.48`-scale `SKM_FP_KnightArms` + `0.86` shield hack + duplicate `FirstPersonArmsMesh`/`ViewmodelRoot` code from `AAshenCharacter`.
  - Unified 1P directly onto John's single body (`GetMesh()` + live Mutable gear + `WeaponMeshComp`/`ShieldMeshComp` on canonical `weapon_r_socket` / `shield_l_socket` at `1.0` scale); head bone hides in 1P and unhides automatically for external cameras (camp/cutscene/audit), while arms/torso/legs stay visible.
  - *(Note: `WeaponDataAsset` combat anim slots still reference legacy `A_FP_Knight_*` clips; `PlayCompatibleBodyAnim()` safely guards skeleton compatibility until Commit 4 wires John's `A_John_Combat_*` clips + hand/grip/twist fixes.)*
- [ ] **Commit 4 — Real Hands, Shield-on-Hand Grip & Twist-Bone Check:**
  - Parent shield grip cleanly to `shield_hand_l_socket` (eliminating `lowerarm_l` vs `hand_l` fighting).
  - Verify whether Mutable's generated `SkeletalMesh` inherits `ABP_Body_PostProcess` (fix forearm twist/candy-wrap if dropped).
  - Replace the fixed 34–42° finger curl table + locked metacarpals with proper per-weapon grip poses / hand IK.
  - Fix remaining starter gear geometry/UV issues (shield rear handle, single-loft Forma crossguard + UVs, belt/scabbard fit, replace temporary `Starter_Boots`).
- [ ] **Commit 5 — Honest Live-Play Fit & Logic Suite:**
  - Strip tautology/pointer-only "visual" tests from `AshenCombatTests.cpp` and `AshenWorldTests.cpp`.
  - Add a real rendered (non-NullRHI) live-PIE check that measures hand-to-grip distance and gear-to-body clearance in mm across real animations against failing thresholds.
  - Make the base body FBX/blend reproducible in version control (Git LFS or export script).

---

## Upcoming Stage 2 Pillars (Paused Until Commits 3–5 Pass User PIE)
- [ ] **Phase 2D — Shared Modular Equipment & Clean Dismemberment/Drops:** Complete `Mutable` gear sharing between Player & Rivals + hero cloak + clean death drops and dismemberment.
- [ ] **Phase 2E — 1-Creature-at-a-Time Monster Rework:** Ash Hound → Highland Troll → Cairn Vault Guardian (individual user PIE sign-off per creature).
- [ ] **Phase 2F — Unified Magic (`Channel-to-Cast`) & Sensory Proofs (`Sight` / `Hearing` / `Perception`).**
- [ ] **Phase 2G — Floor 1 Vertical Slice Assembly:** Cohesive Highland Frontier Overland + Village hub + Modular Dungeon run.

## Deferred (Stage 3–4)
- Floor 1 Overworld PCG + Starting Town POI, additional weapon/class trees, Floor 1 Boss & save persistence, Unreal Insights profiling (`100–120+ FPS`).
