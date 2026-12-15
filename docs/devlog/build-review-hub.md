## 2026-12-14 — Builder (Claude) — Review Build phase 1: review hub (option A)   (branch: build/review-hub, commits: 8aaebf1..HEAD)

Status: Checked. Tychus (Art lane) gate: PASS on 94f7dc2/36d1a9a. Kael (Code lane) gate pending; Hayden judges in a Review Build.

Changed:
- `Source/AshenWorld/{Public,Private}/AshenReviewManifest.*`: manifest structs, a strict JSON parser, and an allow-listed spawner call by UFUNCTION name (int32/bool args only).
- `Source/AshenWorld/{Public,Private}/AshenReviewSubsystem.*`:
  - A GameInstanceSubsystem, created only with `-ReviewHub`.
  - Keys 0-9 and I (hide/show the card) come from its own Enhanced Input context. `OpenLevel`, then it applies the preset, viewpoint and spawner; lookdev stations freeze the rival AI.
  - A Slate viewport overlay: a 430 px card, 140 down from the top right, with a 1 px amber edge (Tychus round 1).
  - `-ReviewAutoStation=`/`-ReviewAutoHide`/`-ReviewShot=` for offscreen checks.
  - Build.cs adds EnhancedInput.
- `AshenLookDevRig`: viewpoint names live in one table (`GetViewpointNames`/`FindViewpointIndexByName`).
- `Config/DefaultGame.ini`:
  - Adds `[/Script/AshenWorld.AshenReviewSubsystem]` (HubMap + AllowedSpawners).
  - `Config/Review` is staged as UFS.
  - The 3 `MapsToCook` lines are removed; the manifest is the one source.
- `Config/Review/review_manifest.json`: a sample with 5 stations over today's 3 maps. Station 4 is the neutral 6500K studio (Tychus: no exterior mood in the dungeon gym).
- `tools/review_manifest.py` + `tools/test_review_manifest.py`: a pure-Python validator plus 22 planted defects. CI runs both.
- `tools/ue5_build_review_hub.py` + `Content/Maps/L_ReviewHub.umap`: a lit 12 m room built on `ue5_gym_common` helpers.
- `tools/package_review_build.ps1`, `tools/AshenPackaging.ps1`:
  - Maps now come from the manifest plus the hub, and the manifest is validated before the build.
  - Shortcut: `<exe> /Game/Maps/L_ReviewHub -ReviewHub`.
- [RULE-5 REVIEW] 10167d6: new test `AshenWorld.ReviewHub.SampleManifestStationsAndAllowList`; `tools/expected_tests.txt` +1.
- `docs/REVIEW_BUILD.md` (new; how to write the manifest), `docs/CODEBASE_MAP.md`, `README.md`.

Checked (command → result):
- `Build.bat AshenSpireEditor Win64 Development` → `Result: Succeeded`.
- `tools/run_checks.ps1 -Logic` → `[TESTS] PASS (37/37 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- `python tools/test_review_manifest.py` → `OK - 28 checks`; `python tools/check_repo.py` → `[CHECK_REPO] OK ... 0 problems`; CI repo-checks → success.
- `package_review_build.ps1 -NoShortcut` with `ASHEN_REVIEW_DIR=E:\AshenReviewHubTest\Current` (test folder, per John) → `[PACKAGE] PASS (package, 58 s)` (latest, 36d1a9a).
  - Cooked maps: the 3 station maps + L_ReviewHub.
  - `-DryRun` prints the shortcut `... AshenSpire.exe /Game/Maps/L_ReviewHub -ReviewHub`.
- Packaged exe launched like the shortcut (`/Game/Maps/L_ReviewHub -ReviewHub`), offscreen, 60 s per run. The key was pressed through Enhanced Input injection.
  - Hub and stations 1-5, plus hub/3/5 with the card hidden: each run logged `READY`, with loads of 1.0-1.9 s, `0 problem(s)` and 0 `Error:` lines, and the exe was still running at 60 s.
  - Each run logged its mapped key (`mapped keys: One`, …; hide runs: `mapped keys: I`, `review card hidden`). Station 1 logged `spawner StartLiveGoblinPack called`.

Not checked:
- `run_checks.ps1 -Render`/`-All`. It opens a visible window; John said to run it once polite-unreal-jobs makes it offscreen.
- A real keyboard press in a visible window (only injection into the same Enhanced Input action).
- The real `E:\AshenReview\Current` swap and desktop shortcut. That's John's Review Build step; the current build was in use.
- The overlay at resolutions other than 1600x900.

Known problems / still broken:
- Station 3: the gym rival knight lands one hit during the load (HP 52/100) before the station freezes it.
- The Mood A (open-sky) presets render dark in the packaged build; that's the pre-existing lookdev ceiling/sun behavior. No sample station uses them now.
- Noticed, not touched: one `-Logic` run flagged 47 LogPhysics `BoneIndex out of range` warnings in `CampDeathSoulRecoveryAndCrystalThreshold`; the re-run passed with 0 warnings (flaky).
- Noticed, not touched: `package_review_build.ps1` waits only on UBT. When another worktree's AutomationTool was running, my run failed in 1 s with "conflicting instance of AutomationTool".

Needs from Hayden:
- nothing yet; visuals go to him in a Review Build after Tychus.

Next step:
- After polite-unreal-jobs reaches main: merge main and run `run_checks.ps1 -Render` offscreen. Kael reviews the subsystem's input/travel code and the [RULE-5 REVIEW] commit.
