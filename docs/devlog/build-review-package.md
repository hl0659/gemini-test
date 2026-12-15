## 2026-12-14 — Builder (Claude) — Review Build phase 0: package the game with one script   (branch: build/review-package, commits: 86e02b7..HEAD)

Status: Unverified (WIP, paused for an Orca restart). The game target compiles and the cook passes, but staging fails, so nothing has been packaged or launched yet.

Changed:
- Source/*/Private/Tests (AshenCombatTests, AshenWorldTests, AshenVT2CaptureTests): 4 `#if WITH_EDITOR` guards so the game target compiles ([RULE-5 REVIEW] commit 86e02b7). Editor builds compile the same code as before.
- Config/DefaultGame.ini: MapsToCook for the 3 maps; DirectoriesToAlwaysCook for the folders runtime C++ loads by string path (grep of 292 `"/Game/..."` literals outside Tests/ and AshenEditor); `../Config/LookDev` staged as UFS (the only Config JSON the game reads at runtime, AshenLookDevRig.cpp:853); never-cook `/ToolsetRegistry/ToolsetManifestSeed` (generated editor-only packages, cook run 1); `bUseZenStore=False`.
- Config/DefaultEngine.ini: `AshenPackage` DDC graph (file system, path from ASHEN_PACKAGE_DDC).
- tools/package_review_build.ps1 (new): the one BuildCookRun wrapper. It builds into a temp folder and swaps into ASHEN_REVIEW_DIR only on success, keeping Previous. It waits a bounded time for the UBT mutex and creates the desktop shortcut once. Cook output, staging and DDC go under `<review parent>\Cache`, and it records how much system-drive space a run uses.
- tools/AshenPackaging.ps1 (new): shared map, BuildCookRun-argument and cook-verdict helpers. tools/nightly_cook_check.ps1 now calls the package script with `-CookOnly`. tools/AshenEnv.ps1: `Get-AshenReviewDir`.

Checked (command → result):
- `Build.bat AshenSpire Win64 Development -WaitMutex` → `Result: Succeeded`
- `tools/run_checks.ps1 -Logic` → `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/test_nightly_cook_check.ps1` → `[NIGHTLY_SELFTEST] OK - 50 assertions`
- `tools/package_review_build.ps1` with ASHEN_REVIEW_DIR unset → exit 2, "ASHEN_REVIEW_DIR is not set ..."
- Package run 3 cook → `Success - 0 error(s), 9 warning(s)`. Cook took 1174 s and build 3 s; C: use for the run was 0.10 GB.
- Mutable: `LogMutable: Display: Finished compiling Customizable Object CO_Ashen_Hero_Base` during cook (no ini setting needed in UE 5.9).

Not checked:
- Stage, pak, archive, archive size, packaged launch of the 3 maps: not reached, because staging fails (see below).
- `python tools/check_repo.py` and CI after the last commits.

Known problems / still broken:
- Run 3 stage: "A package store manifest or project store is required when staging to IoStore. Expected to find cooked directory E:\AshenReview\Cache\Cooked\Windows". The cooker wrote to `-CookOutputDir` itself, but staging expects a `Windows` subfolder.
- Run 1 hit a full C: (Zen 507); run 2 hit an ensure from never-cooking the `/ToolsetRegistry` root (dropped).

Needs from Hayden:
- nothing. ASHEN_REVIEW_DIR was set once by the worker (`setx ASHEN_REVIEW_DIR E:\AshenReview\Current`).

Next step:
- Make the cook output folder match what staging expects. Then rerun the package, launch each map for about 60 s, collect Failed to load, Missing, Ensure and Fatal lines, and finish this entry.
