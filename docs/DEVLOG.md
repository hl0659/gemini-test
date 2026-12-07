# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-06 — Gemini — Two-engineer peer setup + governing docs cleanup   (branch: docs/governing-docs-and-peer-setup)

Status: Checked

Changed:
- `CLAUDE.md`, `tools/peer_claude.ps1`, `.agents/skills/peer-claude/SKILL.md`: added collaborative two-engineer workflow (`consult`/`review`/`build` modes + `--resume`) so Gemini and Claude check each other's work from one hub.
- `AGENTS.md` (v2.3): clarified Rule 4 vs. Rule 5 (agents may prototype/author freely; shipping new player-visible assets to `main` or paid spend requires Hayden's approval) and updated Roles for the peer workflow.
- `docs/SCOPE_DECISIONS.md`, `docs/ROADMAP.md`, `docs/DESIGN_BIBLE.md`, `docs/WORLD_BIBLE.md`, `docs/GAME_SYSTEMS_DESIGN.md`, `docs/COLOR_VALUE_BIBLE.md`: reconciled governing docs per Hayden's audit (removed "no dummy-grinding" and "Dark-fantasy" lock; demoted `DESIGN_BIBLE.md` below line 5 to working direction; aligned class/specialization acquisition to 3 routes; softened zero-fill-lights to a guideline; kept deleveled world & Rival Climber no-fairness-cap; softened fast-travel & RNG dodge rolls to maybe/TBD).

Checked (command → result):
- `.\tools\peer_claude.ps1 -Mode consult -Prompt "Smoke test..." -Json` → exit 0 (`claude-opus-5-5` loaded `CLAUDE.md` in `plan` mode)
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`

Not checked:
- `tools/peer_claude.ps1 -Mode build` (edit/worktree mode not exercised yet); UE/C++ build (docs/tooling only).

Known problems / still broken:
- `ASSET_SPEC.md` and `CODEBASE_MAP.md` still contain mixed UE 5.8/5.9 labels and a few doc-level machine paths (left out of this pass).

Needs from Hayden:
- Nothing — all 7 doc calls approved before merge.

Next step:
- Merge to `main` after Claude cold review, then resume A0 on `claude/scope-cut-milestone-a`.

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

---

## 2026-12-06 — Gemini — PC Verify of Merged A0+A1+INFRA, ASSET_SOURCES & Standalone FPS Profile (branch: gemini/pc-verify-infra-a0-a1)

Status: Checked

Changed:
- Set persistent PC env vars (`setx UE5_ROOT "D:\UE5\UE_5.9"`, `setx BLENDER_EXE "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"`).
- `docs/ASSET_SOURCES.md`: filled in provenance for Meshy gambeson (`01a245b1-efc9-710f-acf9-045428de1d4b`), temp `ROG_Boots_Medium.fbx` (Fab `ROG_Modular_Assets`), and `Ashen_MasterMale_Mannequin.blend` (`build_master_mannequin.py` from UE5-exportable `MHC_JohnAshenSpire_Body.fbx`).
- `tools/pipeline/profile_insights.py`: fixed UE 5.9 `.rsp` unquoted paths + `Game Frames` steady-state event parsing (`avg/med/p95/p99`) + fail-closed gate on 0 frames/timers (was unconditionally returning `PASS` with `top_timers: []`).

Checked (command → result):
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`
- `tools/run_checks.ps1` → `[BUILD] PASS` | `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=62.2, Moved=162.7cm, Mutable=True)`
- `tools/pipeline/profile_insights.py` on Standalone `-game` 1920x1080 `L_DungeonGym` (RTX 4080, 3s warmup): default settings → `avg=8.06 ms (124.1 FPS), p95=10.08 ms` (`PASS`); `r.VSync 0; t.MaxFPS 0` → `avg=7.41 ms (135.0 FPS), p95=8.92 ms` (`PASS`); `--max-ms 5.0` → `FAIL` (exit 1). Steady GPU top 5 (`7.37 ms` GPU, `3.31 ms` GT work): ShadowDepths/VSM `1.63ms`, Lumen DiffuseIndirectAndAO `1.42ms`, PostProcessing/TSR `1.05ms`, ImageBasedVRS/CAS `0.94ms`, Nanite::DrawGeometry `0.74ms`.

Not checked:
- `AshenPIE.A0GripAndReadability` re-run on merged branch; Blender tool scripts under `BLENDER_EXE`; live Hayden PIE feel on A1.

Known problems / still broken:
- No 60 Hz cap or Standalone FPS regression (`124–135 FPS` steady); `run_pie_verify.ps1`'s `62.2 FPS` is Editor PIE overhead + `-NoTextureStreaming` + short warm-up/Chaos spike window.
- A0 1P framing + 4 Should-fix items from `CLAUDE_REVIEW_A0.md` remain open.

Needs from Hayden:
- Confirm merge of this verified branch to `main` (or approve starting A0 1P framing Option C directly from it).

Next step:
- Implement A0 1P view layer (`CLAUDE_REVIEW_A0.md` Option C) + 4 A0 Should-fix items and capture 2–3 guard-height stills for Hayden.
