# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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

