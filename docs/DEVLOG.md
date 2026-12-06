# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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
