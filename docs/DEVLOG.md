# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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

---

## 2026-12-06 — Gemini — A0 1P View Layer (VT2 Framing), Root-Lock, Palm-Seated Grip & Review Fixes #1–#5 (branch: gemini/a0-1p-framing)

Status: Checked (mechanical checks + 8/8 PIE stills; A0 visual sign-off still open — right-hand thumb pose handed to Claude for fresh eyes)

Changed:
- `WeaponDataAsset.h`, `AshenAnimInstance.*`, `AshenCharacter.*`, `AshenCombat.Build.cs`: implemented data-driven `FAshen1PGuardPose` local-viewer-only 1P view layer (`IsLocallyControlled() && !bExternalView && bArmedNow`) tuned to Hayden's Vermintide 2 sword & shield framing (tucked left shield ~24% width, lower-right sword + 30° CW blade angle, open center ~60%); added hard root-lock + 14 cm horizontal pelvis drift clamp in `SampleSequencePose` (fixing H1 `A_John_Combat_Attack_02` walking ~140 cm out of the 1P camera); documented twist overwrite (Nit #5).
- `tools/pipeline/socket_contract.json`, `SK_Ashen_MetaHuman.uasset`: moved `weapon_r_socket` to curled-palm center `[-8.0, 2.8, +0.55]` via `ue5_apply_socket_contract.py` (fixing finger clipping: `min_grip_mm` `-16.9 mm` → `-3.4 mm`, `min_guard_mm = +13.6 mm`); `SwordGrip` thumb left at neutral RefPose (`0/0/0`, `Oppose=0`) after hitting 2-attempt cap.
- `AshenCombatTests.cpp` *(Review #1/#2/#3)*: added deterministic isolated-mesh sweep-direction assertions in `Pillar2LifeInTheHands` confirming `SlashLeft`, `SlashRight`, `Overhead`, and `ShieldBash` (`hand_l` `+68 cm` in-place) match `PerformActiveBladeSweep`.
- `AshenWorldTests.cpp` *(Review #4 + well-lit QA)*: added 1 cm threshold-crossing self-test on `shield_hand_l_socket`, `r.MotionBlurQuality 0` crisp hand close-ups, and a bright well-lit 1P inspection shot (`01c_1P_Idle_WellLit.png`).

Checked (command → result):
- `tools/run_checks.ps1 -SkipBuild` → `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}` (`min_guard_mm=13.6`, `min_grip_mm=-3.4`, `self_test=1`, `shots=8/8`)
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.9, Moved=156.6cm, Mutable=True)`
- `python tools/test_check_repo.py` & `python tools/check_repo.py` → `6/6 planted violations caught` / `0 problems`

Not checked:
- 5–8 s PIE MP4 motion capture (deferred pending right-hand thumb pose); live Hayden sign-off on A0 & A1 feel.

Known problems / still broken:
- **Right-hand thumb pose (hit 2-attempt cap, handed to Claude):** `ApplyHandPoseLayer` only exposes 2 Euler axes (`Pitch` + `Yaw`, no `Roll`) on `thumb_01_r`; neutral `0/0/0` sits flush on the leather between index & crossguard (`+13.6 mm`), but Hayden rejected the look vs VT2. Needs fresh eyes (3-DOF thumb `Roll` + contact solve, or a real authored 1-frame grip pose asset).
- In 1P PIE smoke, `max_forearm_twist_deg` hits `100.7°` during IK wrist alignment (3P external view stays `8.3°`).
- Noticed, not touched: `AshenCombat.AI.CombosFeintsAndReactiveBlock` hit a one-off RNG flake (`>= 3 windups`) on one run, passed on re-run.

Needs from Hayden:
- Nothing right now — handing `gemini/a0-1p-framing` to Claude for cold review + fresh eyes on the right-hand sword thumb pose.

Next step:
- Claude: cold-review `gemini/a0-1p-framing` (1P view layer, root-lock, isolated sweep test) and propose/implement a clean fix for the right-hand thumb pose (or approve parking thumb micro-pose for A2/A3 authored clips).
