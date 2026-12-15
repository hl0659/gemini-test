## 2026-12-15 — Builder (Claude, Kael item 59) — Package Review Build 3   (branch: review/rb3, commits: 2c9aa4e..HEAD)

Status: Checked (code, package, probe). Every visual and sound is Unverified by eye/ear: Tychus, then Hayden.

Changed:
- Config/Review/review_manifest.json: 5 stations, all changed since RB2 (goblin pack, duel heavy hit, player fireball, player movement, mini dungeon); plain-word cards.
- AshenTestRoomGameMode: `StartLiveGoblinSwarm(PackSize=7, Seed)` (pack layout, swarmers only; John: no Shaman in RB3 goblin stations). StartLiveGoblinPack keeps its signature; both call protected `SpawnLiveGoblinPack(..., bWithShaman)`. Allow-listed in DefaultGame.ini.
- [RULE-5 REVIEW] 2c9aa4e test_review_manifest: defects planted in a fixed fixture, not the shipped manifest.
- AshenReviewSubsystem: frame runs sim one 1/30 s step per frame (30 fps game time), so the -DeterministicAudio WAV stays on the video clock; during a -ReviewDemo the 1 s refill tops up bars only (the shrine reset cancelled the demo fireball and cut swings).
- Merge fix/rb2-goblin-spacing @ 54a7fb4; VP_Ashen_Goblin_Floor1 regenerated from the merged builder (989db1a).

Checked (command → result):
- run_checks -Logic → `[TESTS] PASS (38/38 logic tests succeeded, ...)` (at 989db1a).
- package_review_build → `[PACKAGE] PASS (package, 52 s)`; RB2 kept in E:\AshenReview\Previous.
- review_probe_check (packaged) → `PASS - 5 station(s)`; goblin_pack `pass=1 creatures=7/7 ... sounds=54/20 spacing_median_cm=280/120`; mini_dungeon `pass=1 creatures=15/6 body_pitch_max_deg=72.6/75 crowded_p90=2/2`.
- Before the fixes: clips were 9.6-10.5 fps with 4.5-5.0 s WAVs for 14 s; demo fireball `Fireball_Cast 1, Fireball_Impact 0`. After: 421 frames = 14.03 s, WAV 13.99-14.02 s; `Fireball_Impact 1`; duel `HitFleshHeavy 2, HitArmor 0`.
- window_watch (scope claude.exe, whole session) → `WINDOW_WATCH new_visible=0 other_visible=0`.
- check_repo OK; test_review_manifest `39 checks`; test_build_vt2_sfx_pack OK.

Not checked:
- Listening and looking (Tychus, then Hayden). run_checks -Render. A real key press in a visible window.

Known problems / still broken:
- I re-packaged after the first RB3 package, and the swap deleted RB2 from Previous. RB2 was re-packaged from `dev` b9fde40 (burbot, 2062.7 MB vs 2062 MB) into Previous.
- Clip 4 walks into the arena wall at ~5 s; clip 2 keeps the rival at the top edge; the first inspection frame is blurred.
- fix/goblin-melee-allies (18cb5f5) not in this build (it arrived after packaging started).

Needs from Hayden:
- Sign-off on the build and the RULE-5 list in E:\AshenReview\Current\REVIEW.md.

Next step:
- Tychus watches E:\AshenReview\Current\ReviewCaptures\RB3\*.mp4.
