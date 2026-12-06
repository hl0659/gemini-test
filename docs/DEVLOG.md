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

