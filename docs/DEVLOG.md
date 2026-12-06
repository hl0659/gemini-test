# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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

---

## 2026-12-06 — Claude — Review of A0 + integration merge (branch: claude/elegant-brahmagupta-jjtxq6, commits: 6193440..HEAD)

Status: Unverified (review + merge only; nothing compiled)

Changed:
- Merged `gemini/a0-character-readability` into the Claude branch so A0 + A1 build together (code: no conflicts).
- `docs/proposals/CLAUDE_REVIEW_A0.md`: 4 Should-fix + 1 Nit on A0; 1P framing recommendation = C (data-driven,
  local-viewer-only 1P view layer now; high-guard clips later).

Not checked: compile of the merged branch; any A0 claim beyond reading the diff.

Needs from Hayden: nothing yet — later, pick guard height on screen from 2–3 stills.

Next step: Gemini builds the merged branch and runs the 22 tests (review doc §0).

