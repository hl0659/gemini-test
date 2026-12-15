## 2026-12-14 — Builder (Claude) — Review Build phase 1: review hub (option A)   (branch: build/review-hub, commits: 8aaebf1..HEAD)

Status: Checked. The code and the packaged station loads are checked; visuals await Tychus's gate, then Hayden.

Changed:
- `Source/AshenWorld/{Public,Private}/AshenReviewManifest.*`: manifest structs, a strict JSON parser, and an allow-listed spawner call by UFUNCTION name (int32/bool args only).
- `Source/AshenWorld/{Public,Private}/AshenReviewSubsystem.*`:
  - A GameInstanceSubsystem, created only with `-ReviewHub`.
  - Keys 0-9 come from its own Enhanced Input context. `OpenLevel`, then it applies the preset, viewpoint and spawner.
  - A Slate viewport overlay.
  - `-ReviewAutoStation=`/`-ReviewShot=` for offscreen checks.
  - Build.cs adds EnhancedInput.
- `AshenLookDevRig`: viewpoint names live in one table (`GetViewpointNames`/`FindViewpointIndexByName`).
- `Config/DefaultGame.ini`:
  - Adds `[/Script/AshenWorld.AshenReviewSubsystem]` (HubMap + AllowedSpawners).
  - `Config/Review` is staged as UFS.
  - The 3 `MapsToCook` lines are removed; the manifest is the one source.
- `Config/Review/review_manifest.json`: a sample with 5 stations over today's 3 maps.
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
- `package_review_build.ps1 -NoShortcut` with `ASHEN_REVIEW_DIR=E:\AshenReviewHubTest\Current` (test folder, per John) → `[PACKAGE] PASS (package, 59 s)`.
  - Cooked maps: the 3 station maps + L_ReviewHub.
  - `-DryRun` prints the shortcut `... AshenSpire.exe /Game/Maps/L_ReviewHub -ReviewHub`.
- Packaged exe launched like the shortcut (`/Game/Maps/L_ReviewHub -ReviewHub`), offscreen, 60 s per run. The key was pressed through Enhanced Input injection.
  - Hub and stations 1-5: each run logged `READY`, with loads of 1.0-1.9 s, `0 problem(s)` and 0 `Error:` lines, and the exe was still running at 60 s.
  - Each run logged its mapped key (`mapped keys: One`, …). Station 1 logged `spawner StartLiveGoblinPack called`.

Not checked:
- `run_checks.ps1 -Render`/`-All`. It opens a visible window; John said to run it once polite-unreal-jobs makes it offscreen.
- A real keyboard press in a visible window (only injection into the same Enhanced Input action).
- The real `E:\AshenReview\Current` swap and desktop shortcut. That's John's Review Build step; the current build was in use.
- The overlay at resolutions other than 1600x900.

Known problems / still broken:
- Station 4 (open-sky preset) renders dark in the packaged build. This is the pre-existing lookdev ceiling/sun behavior.
- Noticed, not touched: `package_review_build.ps1` waits only on UBT. When another worktree's AutomationTool was running, my run failed in 1 s with "conflicting instance of AutomationTool".

Needs from Hayden:
- nothing yet; visuals go to him in a Review Build after Tychus.

Next step:
- Tychus gate on the screenshots. Then Kael reviews the subsystem's input/travel code and the [RULE-5 REVIEW] commit.
