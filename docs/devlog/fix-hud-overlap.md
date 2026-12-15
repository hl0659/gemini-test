## 2026-12-15 — Claude (Builder) — HUD: nothing overlaps   (branch: fix/hud-overlap, commits: cad8027..5ed8b46)

Status: Unverified for visual (Tychus review + Hayden live PIE pending); code: see Checked below.

Changed:
- Source/AshenCombat/Private/AshenHUD.cpp: currency strip ("COIN | CORES | CRYSTALS | PACK") is now the top of a
  top-right stack. It is DPI-scaled (engine `UUserInterfaceSettings::GetDPIScaleBasedOnSize`, 1.0 at 1080p), sized to
  its text, and publishes `TopRightStackX/Width/Bottom`. Bottom-left vitals publish their right edge incl. labels
  (`BottomLeftVitalsRight`); skill bar, loot toast and squad subtitles start no further left than that.
- Source/AshenCombat/Public/AshenHUD.h: getters for the above.
- Source/AshenWorld/Private/AshenDungeonHUD.cpp: DUNGEON EXPEDITION card is placed under the strip (same column, same
  scale, no fixed y=18); world-point prompt keeps clear of the vitals labels. Status banner drops below the card only
  if their columns would meet.
- Cause: both drew at y=18..22 in the same top-right corner (strip 300x32 at y=22, card 332x96 at y=18).
- Also found and fixed: at 1280x720 the HP/STA/MP/POS labels ran behind the first skill card (stations 1, 3, 5).

Checked (command → result):
- tools/check_repo.py → `[CHECK_REPO] OK ... 0 problems`
- tools/check_lfs_diff.py → `[CHECK_LFS_DIFF] OK ... 0 problems`
- tools/package_review_build.ps1 (ASHEN_REVIEW_DIR=E:\AshenReview\hud-overlap\Current) → `PASS (package, 66 s)`
- 1P frames at 1280x720, 1920x1080, 2560x1440, 3440x1440, stations 1, 3, 5, t=1 s and 6 s (frame_0030/0180), 12 runs x 211
  frames, game args -ReviewFramesView=1p -ReviewFramesSec=7 plus -ResX/-ResY (review_probe_check has no res option).
  Contact sheets: E:\AshenReview\hud-overlap\Evidence\contact_<WxH>.png. Read by eye by the Builder (not a visual pass).
- tools/run_checks.ps1 -Logic (first try blocked: an UnrealEditor was open; rerun after it closed) → exit 0, all tests `Result={Success}`
- tools/window_watch.py around one hidden packaged-game launch (1920x1080, station 5) → `WINDOW_WATCH new_visible=0 other_visible=0`
- CI: see the PR/branch checks (no PR opened).

Not checked:
- Live PIE by Hayden; other stations (2, 4) and other states (loot prompt, toast, banner, subtitles, frost-aura
  ward, dev overlay on) at each resolution — not triggered in these frames.
- No automated overlap measurement exists; verdict is by eye.

Known problems / still broken:
- Enemy nameplates overlap each other when goblins crowd (station 1 t=1 s, station 5); same at every resolution.
  Not a layout bug in the fixed HUD; left alone (crowding is fine per Hayden 2026-12-15).
- Vitals, skill bar and enemy plates are not DPI-scaled, so they look small at 1440p; only the top-right stack and
  nothing else scales. The dev overlay (left, 455 px) would meet the top-center header at 1280 wide if shown.

Needs from Hayden:
- Judge ONLY: top-right strip + expedition card stacked, no overlap, readable; bottom-left labels clear of skill bar.
  Intentionally rough (ignore): crowded nameplates, small bottom HUD at 1440p. Where to look: station 5 mini dungeon, 1P, 1920x1080 and 1280x720.

Next step:
- Tychus review; decide whether to DPI-scale the rest of the HUD (design call).
