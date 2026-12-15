## 2026-12-14 — Builder (Claude) — Polite Unreal jobs   (branch: chore/polite-unreal-jobs, commits: bd4464e..b46401e + docs commit)

Status: Checked (code); offscreen capture size is a known defect (below)

Changed:
- tools/AshenEnv.ps1: `Invoke-AshenPolite` (block runs with this PowerShell at BelowNormal; children inherit it at creation; `ASHEN_UE_PRIORITY` overrides), `Install-AshenUbtConfig`, `Reset-AshenPieWindowSize`, `Get-AshenUbtProcesses` / `Wait-AshenUbtIdle`.
- tools/ashen_paths.py: `ue_polite_kwargs()` (BelowNormal `creationflags`) and `ue_pie_window_args()` for Python launchers.
- UBT: project scope, not user scope. UBT 5.9 reads `<project>\Saved\UnrealBuildTool\BuildConfiguration.xml` (XmlConfig.cs), but `Saved\` is not in git and UBT creates an empty one, so `Install-AshenUbtConfig` writes it before each run_checks build: `MaxParallelActions=24`, `ParallelExecutor/ProcessPriority=BelowNormal`. 24 is already UBT's default here (one per physical core, 8P+16E); the cap stops it climbing to 32 (`bAllCores`). Priority is the real change: UBA runs compiles at Normal on hybrid CPUs (`UnrealBuildAcceleratorConfig.cs:403`).
- Config/DefaultEngine.ini `[DevOptions.Shaders]`: pins UE 5.9's defaults (`WorkerProcessPriority=-1`, `PercentageUnusedShaderCompilingThreads=50`, `NumUnusedShaderCompilingThreads=3`).
- Runners converted (BelowNormal): run_checks (build, logic, render), nightly_cook_check, run_dungeon_gym, run_kit_gym, run_lookdev_studio, run_retarget_rig, visual_harness.py (PIE + anim sampler), vt2_harness.py. Offscreen added: run_checks -Render, visual_harness.py, vt2_harness.py (gyms/lookdev/reel/gear sync were already offscreen; all other launches are -NullRHI). Docstring usage lines now say -Unattended -NoSplash.
- Left: tools/package_review_build.ps1 (unmerged build/review-package; once both merge it can drop its local `Get-AshenUbtProcesses`/`Wait-AshenUbtIdle` and wrap RunUAT in `Invoke-AshenPolite`). `tools/run_ue_python.ps1` does not exist on main.
- tools/test_run_checks.ps1: 6 helper checks ([RULE-5 REVIEW] c7cdb0d, with the run_checks/visual_harness changes).

Checked (command → result):
- Rebuild of the 4 Ashen modules (40 actions), D/P alternating → default 29.8 s, 25.4 s (mean 27.6); polite 28.1 s, 25.7 s (mean 26.9) = -2.5 % (noise). cl.exe sampled: default `Normal`, polite `BelowNormal`, 24 concurrent in both.
- Cook (3 review maps, cold DDC, review-package's own `-CookOnly` in a temp worktree, BelowNormal) → `Cook command time: 1207.38 s` vs 1174 s (review-package run 3, cold, Normal) = +2.8 %; `Success - 0 error(s), 9 warning(s)`, `Packages Cooked: 1590`; cook editor and all 29 SCWs `BelowNormal`. UAT then exited 103 at its stage receipt check (game target not built in the temp worktree; not part of the cook). Output + DDC + worktree deleted.
- `run_checks.ps1 -Render -SkipBuild` offscreen, 4 runs → 7/7 PASS each, 0 UE windows from this worktree, telemetry 61.6 FPS vs 60.8 windowed. Log-open→last-test 69–73 s vs 73 s windowed baseline (goblin-locomotion run 21:14, same flags but -Windowed) = 0 to -5 %.
- `powershell -File tools/test_run_checks.ps1` → `[RUN_CHECKS_SELFTEST] OK - ... 6 polite-job helper checks` (3 of them failed as expected with planted bugs in AshenEnv).
- `run_checks.ps1 -Logic` (after rebase on main) → `[BUILD] PASS` (priority BelowNormal, project BuildConfiguration.xml written) and `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - ... 0 problems`; `test_visual_harness.py` 9/9, `test_nightly_cook_check.ps1` 50 assertions, `test_check_repo.py` 14/14.

Known problems / still broken:
- Offscreen PIE capture size. Windowed baseline: 1280x722 for all 148 shots. Offscreen run 1: 954x502, then 634x442 after the co-op test; runs 2–3 kept shrinking (634x442 → 622x362) because PIE saves its window size to `Saved\Config\WindowsEditor\EditorPerProjectUserSettings.ini`. Attempts: (1) -ResX/-ResY 1286x760 + ClientWindow ini override, (2) -ResX/-ResY only — both failed; (3, John) `Reset-AshenPieWindowSize` + `-ini:` override → stable over 2 runs but 1280x690 (122 shots) / 1274x684 (15) / 1280x722 (1) for A0/A15/CombatTestRoom and 634x442 (11) for LiveDungeonGymSmoke, MutableArms1PVerification, VisualHarnessTier1 (after CoopListenServerClientSmoke's 2-client PIE). Shipped windowless anyway (John's option A). SSIM against windowed goldens cannot run (size mismatch). Follow-up (John to spec): pin the PIE viewport size inside the tests/harness, and restore play settings after the co-op test.
- Cook keeps only 3 threads free: 29 SCWs on 32 threads (the commandlet uses `NumUnusedShaderCompilingThreads`, not the 50 % rule). Not changed untested; raising it to 8 (24 SCWs) needs one more cold cook (~20 min).
- Tests that need a visible window: none fail offscreen; the 6 PIE capture tests above need a fix for correct capture size.

Not checked:
- vt2_harness.py and the gym/lookdev/retarget runners were not run on this branch (flags/priority only). The 5.9 cook commandlet's SCW thread cap was only observed during the cook, not read from source (engine .cpp not installed).
- Hayden's desktop feel while jobs run (no input-latency measurement).

Needs from Hayden:
- nothing (John chose windowless now, fix the size later)

Next step:
- Follow-up branch: fixed PIE viewport size for offscreen captures, then re-baseline SSIM against the Hayden-approved references.
