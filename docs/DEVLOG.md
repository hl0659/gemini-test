# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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

---

## 2026-12-06 — Claude — A1 review fixes + INFRA #1–#2 repo checks   (branch: claude/elegant-brahmagupta-jjtxq6, commits: 5efb338..f3234f6)

Status: Checked (repo checks + CI) · Unverified (C++ fixes, run_checks.ps1 edits: need PC build)

Changed:
- `AshenAIController.cpp`, `AshenCombatComponent.cpp/.h`: Gemini A1 review fixes (stale reactive block after stagger; tell lead in phase time, re-armed on heavy promotion).
- `tools/AshenEnv.ps1`, `tools/ashen_paths.py` (new): only readers of `UE5_ROOT`, `BLENDER_EXE`, `ASHEN_LOCAL_AI_REPOS`; ~40 tools scripts now resolve repo paths from their own location.
- `tools/check_repo.py` + `tools/test_check_repo.py` (new): 6 repo invariants + self-test planting one violation per rule.
- `tools/expected_tests.txt` (new) + `tools/run_checks.ps1`: exact passed test names must match the list (was a hard-coded 22). **Judge change — needs Reviewer + Hayden.**
- `.github/workflows/repo-checks.yml` (new): self-test + check on every push; PRs touching tests/thresholds/checkers fail until labelled `test-change-approved`.
- `docs/ASSET_SOURCES.md` (new): 8 catalog source files that live only on Hayden's PC.

Checked (command → result):
- `python3 tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems` (failed with 8 catalog-ref problems before ASSET_SOURCES.md existed)
- GitHub Actions run 47596332761 @ f3234f6 → `check-repo success`, `judge-change-tripwire success` with 6 warning annotations.

Not checked:
- C++ fixes and every `.ps1` edit — no UE/pwsh in the cloud lane. `Path={...}` parsing of UE test lines in `run_checks.ps1` is assumed.
- Python tool scripts were only compiled, not run (need UE/Blender).

Known problems / still broken:
- `run_checks.ps1` and other runners now **require `UE5_ROOT`** (and Blender runners `BLENDER_EXE`); unset → clear error.

Needs from Hayden:
- Nothing. Judge changes (test-name matching, CI tripwire + `test-change-approved` label) Hayden-approved 2026-12-06.

Next step:
- Gemini: `setx UE5_ROOT <UE 5.9 folder>` once, rebuild, `tools/run_checks.ps1` → expect `22/22 … names match tools/expected_tests.txt`.
- Gemini (Hayden asked): PIE smoke FPS trend 116.9 → 97.4 → 86.2 → 64.8 → 67.5 → 60.5 across sessions. Check for a 60 Hz cap
  (vsync / `t.MaxFPS`), then one `tools/pipeline/profile_insights.py` capture in Standalone (not editor PIE): report avg/p95 ms and top 5 costs.
