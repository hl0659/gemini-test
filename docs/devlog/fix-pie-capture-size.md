## 2026-12-14 — Builder (Claude) — Offscreen PIE captures at a fixed 1280x722   (branch: fix/pie-capture-size on chore/polite-unreal-jobs, commits: cbf4be2..549696a + docs commits)

Status: Gate-approved (Kael, cbf4be2..9f75c72); S1 follow-up 549696a Checked.

Changed:
- Source/AshenEditor/Private/AshenPIEViewportPin.cpp/.h (+ module registration, `SlateCore` dep): while `GIsAutomationTesting`, on each PIE start, resizes every PIE window by the measured viewport error until the game viewport is 1280x722 (offscreen Slate draws its title bar inside the window: 1280x722 window gives a 1280x690 viewport). Logs an Error after 10 s, so the run fails. Interactive PIE is not touched.
- [RULE-5 REVIEW] AshenCoopPIETests.cpp: saves and restores NewWindowWidth/Height/Position/CenterNewWindow with the other play settings. AshenWorldTests.cpp: the one bShowUI shot (`10_TestRoom_GoblinDismemberAndLoot`) uses `bInRestrictToGameViewport`, so it is viewport + HUD at 1280x722, not the whole window (windowed reference is 1286x760).
- 549696a (Kael S1, rule 8): deleted Reset-AshenPieWindowSize (AshenEnv.ps1), ue_pie_window_args (ashen_paths.py) and their -ini: call sites in run_checks, visual_harness.py and vt2_harness.py.
- [RULE-5 REVIEW] tools/CheckVerify.ps1 `Test-AshenCaptureSizes` + run_checks -Render: fails if any PNG written under Saved/QA this run is not 1280x722 (or none written). test_run_checks.ps1 covers empty, right and wrong size.

Checked (command → result):
- `run_checks.ps1 -Render -SkipBuild` run 1 → FAIL `avg_fps (41.5) < 45`, but 148/148 PNGs were 1280x722 (Python histogram). GPU was already 37 % busy with no Unreal running (Hayden on the PC). Earlier offscreen telemetry (61.6) came from the 634x442 viewport.
- Run 2 → `PIE telemetry OK (FPS=61.4 ...)`, `Capture sizes OK (148 PNGs: 1280x722=148)`, `PASS (7/7 render tests ...)`. Run 3 → FPS=55.8, `Capture sizes OK (148 PNGs: 1280x722=148)`, `PASS (7/7 ...)`. `[PIE_VIEWPORT] pinned` was logged for every PIE session, including both co-op viewports and the 3 tests after co-op.
- SSIM (tools/visual_harness.py `compute_ssim_files`; scripts and runs kept outside the repo) against the windowed goblin-locomotion run (Dec 14 21:10, same base dac7972), all 148: run 3 min 0.4131, median 0.9763; run 2 min 0.4431, median 0.9658. Run 3 worst 5: A0 05_Ext_RightHandSwordGrip_Lit 0.4131, VH 02_LookDown60 0.4593, VH 03_LookDown80 0.4816, A15 mp4 frame_0020 0.4831, PIEVerify 1P_ArmedView 0.4847. GoblinDismember (reference cropped to its viewport at x=3, y=35) 0.8441.
- Noise floor (same shots): offscreen run 2 vs run 3 min 0.4845; windowed goblin vs windowed main (Dec 13) min 0.4489. 46/47 still shots are within 0.05 of a noise floor. Outlier: 05_Ext_RightHandSwordGrip_Lit (0.41 vs floor 0.47), where run 3 caught a different grip pose (contact sheet checked). Framing and HUD line up with the windowed shots.
- `python tools/visual_harness.py --run-ue --ref-dir <windowed VisualHarness>` → `[VISUAL_HARNESS] Checked - 4 presets graded`, 4/4 PNGs 1280x722, SSIM 0.358/0.415/0.403/0.716 (flagged CHANGED; windowed-vs-windowed on the same shots is 0.45–0.58).
- S1 (549696a), with the saved PIE window set to 634x440 first: runs 4/5 FAIL telemetry (38.1/42.2 FPS, another worktree's editor + 16 SCWs, GPU 50–76 %) and runs 6/7 FAIL on a `LogHttp` timeout to google.com/generate_204 (network). All four wrote 148 PNGs at 1280x722. Runs 8 and 9 in a row → `Capture sizes OK (148 PNGs: 1280x722=148)`, `PASS (7/7 ...)`, FPS 53.9 / 58.0, 0 visible windows.
- `run_checks.ps1 -Logic` → `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)` (build `Result: Succeeded`).
- `powershell -File tools/test_run_checks.ps1` → `[RUN_CHECKS_SELFTEST] OK - ... 6 polite-job helper checks, 3 capture-size checks`.
- No visible windows: a window watcher (EnumWindows + IsWindowVisible on UnrealEditor*/SCW PIDs, every 0.5 s) → `samples_with_visible_UE_window=0` in render runs 1–3; no VISIBLE line during the visual_harness run.

Not checked:
- Windowed (non-offscreen) runs with the pin; vt2_harness.py (1280x720, its own test); interactive PIE (the pin is gated off there, by reading the code only).
- vt2_harness.py and visual_harness.py were not rerun after 549696a (only their -ini: argument was removed; test_visual_harness 9/9).

Known problems / still broken:
- Nit (Kael): Test-AshenCaptureSizes scans all of Saved\QA by write time, so any other tool writing PNGs there during a render run fails it.

Needs from Hayden:
- nothing. Kael: 2 [RULE-5 REVIEW] commits (116c851, e5a215e).

Next step:
- John: put on dev for the Review Build.
