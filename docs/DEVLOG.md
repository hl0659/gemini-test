# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-05 — Session 31: ROG Purge, Rule 7 Codification, ONE Data-Driven Gear Pipeline & 2-Iteration Visual Escalation

### What Changed
- **Codified Rule 7 ("Zero Band-Aids & One Repeatable Pipeline Only"):** Permanently added to `.agents/rules/asset-discipline.md` and `AGENTS.md`; deleted 10 obsolete one-off scripts (`build_ashen_wool_cloak.py`, `rig_cloak_type1_bonechain.py`, `conform_rog_to_john.py`, `conform_meshy_gambeson_to_john.py`, `fix_fp_knight_thumb_weights.py`, `ue5_import_conformed_rog.py`, `ue5_import_meshy_gambeson_and_ab.py`, `build_starter_armor_foundation.py`, `ue5_build_stepC_foundation.py`, `ue5_build_step3_mutable_and_cloth.py`) and gitignored abandoned `Content/ROG_Modular_Assets/` (687 MB).
- **ONE Canonical Data-Driven Pipeline (`Config/Equipment/GearCatalog.json` → `tools/blender/onboard_gear.py` → `tools/ue5_sync_gear_catalog.py`):**
  - Created `Source/AshenCombat/Public/AshenGearTypes.h` (`EAshenGearSlot`, `FAshenGearTableRow`), refactored `UAshenEquipmentComponent` & `AshenEnemyCharacter` to resolve all default slots dynamically from `/Game/Data/DT_AshenGear` (zero hardcoded `ROG_*` options/paths), and upgraded `AshenMutableBuilder` (`SyncGearDataTableFromJson()`, multi-material `WireSkeletalMeshV2`, dynamic `BuildHeroMutableObject()`).
  - Fixed UE 5.9 FBX Armature container-name bug (exporting Blender Armature as `"Armature"` eliminates the extra root bone → `CO_Ashen_Hero_Base` compiles with **0 warnings / 0 errors** across all 5 slots: `Chest`, `Legs`, `Feet`, `Hands`, `Waist`).
  - Built native Master-Mannequin **Constructed Leather Gauntlets** (`Starter_Gloves`: matte pebbled oiled leather, smooth rounded fingertips, beveled wrist cinch strap, forged wrought-iron buckle — 2 materials wired into Mutable), **Tailored Dark-Brown Wool Trousers** (`Starter_Trousers` with `MI_Ashen_WoolTrousers`), contoured leather `Starter_Belt` + forged buckle, cleanly sleeve-trimmed `Meshy_Gambeson` (raised collar `>=1.545m`, zero bare shoulder skin, distal sleeve trimmed 5.2 cm proximal to wrist), and temporary flat-sole rigid 6-bone `Starter_Boots`.
  - Generated free Starter Boots concept preview (`docs/concept/concept_starter_boots_v1.jpg`, 0 Meshy tokens spent) awaiting user approval for 35-token Meshy generation + 1-line `GearCatalog.json` swap.
- **Exported Live UE5 Combat Pose:** Saved `ArtSource/Characters/MasterRig/live_combat_pose.json` for exact Blender calibration against `A_John_Combat_Idle_01` (confirmed `hand_l` rolls `-90°` relative to `lowerarm_l`).

### How It Was Verified
- **C++ Build & Automation:** `tools/run_checks.ps1` → **`[BUILD] PASS` | `21/21` C++ tests PASS** (`AshenCombat` + `AshenWorld`).
- **UE 5.9 Mutable Sync:** `tools/ue5_sync_gear_catalog.py` → `GEAR_CATALOG_SYNC_SUMMARY={"dt_ok": true, "mut_ok": true, "co_compiled": true}` (`0` Mutable warnings).
- **Blind Visual Critic (`AshenPIE.WhiteLightShieldGlovesAudit`, fresh zero-context passes — STOPPED AT 2-ITERATION CAP, NOT PIE-READY):**
  - *Verified clean:* `Starter_Gloves` palm/fingers/matte leather/zero skin poke-through, `Starter_Trousers` dark brown wool, `Meshy_Gambeson` collar, zero bare fingernails, zero `ROG` artifacts.
  - *Open Blockers (awaiting user go-ahead on structural fix pass):*
    1. **`SHOT_01`/`SHOT_02` (Shield Rim & Rear Handle):** Meshy shield's low-poly baked rear handle (`10 cm` behind deeply curved shell) forces a tradeoff between white sleeve nicking the right shield rim (`SHOT_01`) and handle clipping index/middle fingers (`SHOT_02`); `+2.2 cm` gauntlet cuff flare shows a dark cavity underneath. **Fix:** Replace baked Meshy rear handle with a smooth forged-iron + leather-wrapped handle `12 cm` behind rim + tighten gauntlet cuff flare `2.2 cm → 1.4 cm`.
    2. **`SHOT_03` (Longsword Crossguard & Grip):** Intersecting `_blade_seat` loft created a black seam band across the crossguard, Forma `unwrap(angle=45)` shows patchy metal UV tiles, and `weapon_r_socket` is `~1.5 cm` too close to the crossguard. **Fix:** Pure single-loft crossguard (remove `_blade_seat`), clean continuous planar UVs, shift `weapon_r_socket` `1.5 cm` lower on grip.
    3. **`SHOT_01`/`SHOT_04` (Hip Scabbard & Belt/Buckle):** Left-hip belt slightly touches a Gambeson fold, scabbard throat shows a small gap in `SHOT_01` while hanger touches side-lacing in `SHOT_04`, and gauntlet wrist buckle sits slightly sunk into the leather strap. **Fix:** `+3 mm` belt clearance, move `scabbard_hip_l` `2 cm` outer-lateral with closed belt loop, lift wrist buckle `+2.5 mm`.

### Exact Next Step
1. User decision on: (a) running the 3-item **Structural Fix Pass** above to clear `AshenPIE.WhiteLightShieldGlovesAudit` (`blockers=0`), and (b) optionally approving `35` Meshy tokens for [concept_starter_boots_v1.jpg](file:///e:/AshenSpire/docs/concept/concept_starter_boots_v1.jpg).
2. Wire **Option B Unified Mutable 1P Arms/Gloves** + 1P Head+UpperNeck culling (`WhiteLight` `13`) + fix bare-chest horizontal UV seam (`WhiteLight` `04`), then pass full `AshenPIE.WhiteLightCharacterAudit` (`prep_visual_audit.py verify` exiting `0`, `blockers=0`) + `run_checks.ps1` + `run_pie_verify.ps1` before inviting the user to UE5 PIE.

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

