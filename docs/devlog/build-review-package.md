## 2026-12-14 — Builder (Claude) — Review Build phase 0: package the game with one script   (branch: build/review-package, commits: 86e02b7..HEAD)

Status: Checked (package run 4 and the 3-map packaged launch passed; nothing visual was judged)

Changed:
- Source/*/Private/Tests (AshenCombatTests, AshenWorldTests, AshenVT2CaptureTests): 4 `#if WITH_EDITOR` guards so the game target compiles ([RULE-5 REVIEW] 86e02b7). Editor builds compile the same code; in a game build these 4 checks compile out.
- Config/DefaultGame.ini:
  - MapsToCook for the 3 maps.
  - DirectoriesToAlwaysCook for the folders runtime C++ loads by string path (grep of 292 `"/Game/..."` literals outside Tests/ and AshenEditor).
  - `../Config/LookDev` staged as UFS (the only Config JSON read at runtime, AshenLookDevRig.cpp:853).
  - Never-cook `/ToolsetRegistry/ToolsetManifestSeed` (generated editor-only packages).
  - `bUseZenStore=False`.
- Config/DefaultEngine.ini: `AshenPackage` file-system DDC graph (path from ASHEN_PACKAGE_DDC).
- tools/package_review_build.ps1 (new): the one BuildCookRun wrapper. It archives to a temp folder and swaps into ASHEN_REVIEW_DIR only on success, keeping Previous. It waits a bounded time for the UBT mutex and creates the desktop shortcut once. Cook output, staging and DDC go under `<review parent>\Cache`, and it logs system-drive GB used.
- tools/AshenPackaging.ps1 (new): shared helpers. tools/nightly_cook_check.ps1 delegates its cook (`-CookOnly`). tools/AshenEnv.ps1: `Get-AshenReviewDir`.
- tools/test_nightly_cook_check.ps1: temp ASHEN_REVIEW_DIR for the fake env, plus 2 new assertions ([RULE-5 REVIEW] 6059b9f).

Checked (command → result):
- `Build.bat AshenSpire Win64 Development -WaitMutex` → `Result: Succeeded`
- `tools/run_checks.ps1 -Logic` (Source unchanged since) → `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/test_nightly_cook_check.ps1` → `[NIGHTLY_SELFTEST] OK - 52 assertions`
- `tools/package_review_build.ps1` (run 4) → `[PACKAGE] PASS`.
  - Phases: build 2 s, cook 33 s (warm DDC; the cold cook in run 3 took 1174 s), stage+pak 6 s, archive 11 s; total 132 s.
  - Archive 2061.4 MB; C: used 0.05 GB.
  - Cook log: `Success - 0 error(s), 9 warning(s)`, `Packages Cooked: 1590`.
- Packaged exe, 60 s per map (`-windowed -log`), grep for Failed to load, Missing, Ensure, Fatal, Error: → 0 `Error:` lines on all 3 maps; every map ran to 60 s.
  - The only remaining hit on each map is `LogAudio: Display: No default SoundConcurrencyObject specified (or failed to load)`.
  - Excluded as noise: 4 optional profiler DLL probes per map (aqProf, VtuneApi, VtuneApi32e, WinPixGpuCapturer).
- Mutable: CO_Ashen_Hero_Base compiles at cook time (`Finished compiling Customizable Object CO_Ashen_Hero_Base`). The packaged game builds the hero at runtime (`Started Update Skeletal Mesh Async. CO/COI = CO_Ashen_Hero_Base`, `Generated mesh 'Body_…'`). No ini setting was needed in UE 5.9.
- `python tools/check_repo.py` → `[CHECK_REPO] OK`

Not checked:
- Visuals or gameplay in the packaged build (nobody looked at the screen; Hayden judges in a Review Build).
- Whether AshenLookDevRig reads the staged presets JSON at runtime (the file is in the UFS manifest, but no rig log line appeared on these maps).
- The ConflictingInstance retry path (no other UBT was running during runs 3 and 4).
- Shipping config; nightly `-Cook` end to end.

Known problems / still broken:
- Warnings left on each map: GameFeatureData primary-asset scan rule skipped (module not in the game target), and `bEnableMotionControls` set while motion controls are disabled. L_CombatTestRoom also logs a NavMesh tile-bits rebuild warning.
- Runs 1–3 failed (C: full, ToolsetRegistry ensure, cook-dir/stage path mismatch); each fix is in its own commit.

Needs from Hayden:
- nothing. ASHEN_REVIEW_DIR was set once by the worker (`setx ASHEN_REVIEW_DIR E:\AshenReview\Current`).

Next step:
- Kael gate: read `tools/package_review_build.ps1` (swap/rollback, mutex wait) and the two [RULE-5 REVIEW] commits first.
