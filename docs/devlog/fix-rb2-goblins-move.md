## 2026-12-15 — Builder (Claude, Kael item 51) — Goblins move and fight in the review hub   (branch: fix/rb2-goblins-move, commits: be056fb..HEAD)

Status: Checked (code). Visuals (arena look, goblin motion): Unverified until Tychus, then Hayden in live PIE.

Changed:
- tools/package_review_build.ps1: RunUAT through `Invoke-AshenPolite -FilePath` (hidden, BelowNormal). The function lives here, not in AshenPackaging.ps1.
- Nav root cause (confirmed in a cooked build): `AshenEnemyAIBuilder::BuildAndVerifyNavMesh` hand-built the test-room volume brush without `csgPrepMovingBrush`. The editor read 2350 cm bounds from the verts, but the cooked game read size 0 (`REVIEW_PROBE_NAV ... size=V(0)`). The engine then calculated 3 tiles, recreated the dtNavMesh and dropped the 27 baked tiles. Fix: `UActorFactory::CreateBrushForVolumeActor` (the editor factory's own path). L_CombatTestRoom rebuilt with its builder (lfs-locked). `bForceRebuildOnLoad` was not needed.
- AAshenAIController::MoveTowardLocation stall watchdog: under 20 cm in 1.5 s toward a far goal, whatever the path status, counts as a failed move. It is logged once (Display), counted in `BrainTelemetry.MoveStalls`, and the agent steers directly for 1.5 s.
- L_CreatureArena + tools/ue5_build_creature_arena.py:
  - Layout: empty 40 m floor (warm grey, 2 m grid), 60 cm walls, 6500K key and fill, fixed exposure.
  - Nav: runtime navmesh. GameMode: AAshenTestRoomGameMode, not edited.
  - Manifest: stations 1 and 2 moved there.
- Review probe (`-ReviewProbe`; manifest `probe` block, all keys required; C++ parser and review_manifest.py share the same ranges and 7 planted fixtures each):
  - What it checks, over 10 s:
    - each enemy moves at least min_moved_cm;
    - each closes within engage_cm, or its RangedCastMaxCm for casters, or attacks;
    - each starts on the navmesh;
    - each stays grounded: floor gap, mesh pitch/roll, head bone height;
    - the station reaches min_attacks and min_sound_events (sound check is off: 0).
  - Output: `REVIEW_PROBE station=<id> pass=<0|1>`, per-creature lines, ReviewProbe_<id>.json, and REVIEW_PROBE_NAV on every station. The idle player's vitals are refilled every 1 s.
  - Frames: `-ReviewFrames=`, `-ReviewFramesView=inspect`.
- tools/review_probe_check.ps1 (new; per-station hidden launch check):
  - Fails a station on: pass=0, no READY, any `Error:`, `Recreating dtNavMesh`, or missing JSON.
  - Start-AshenPackagedGame gained `-Map` and `-PrefixArgs`.
- Kael should-fix (b288ed7): under `-ReviewHub` AAshenHUD hides its developer overlays (top-left controls legend, test-room arena banner and pad prompt; HUD-side flag, GameMode untouched). Gameplay HUD stays. READY reports a problem if they show on a station, so review_probe_check fails. No H toggle: H is already Inspect.

Checked (command → result):
- FAIL before (build without the nav fix, test room): `tr_goblin_pack pass=0 moved_ok=0/8 on_nav=0/8 attacks=0/1 moved_min_cm=91`; `tr_duel_frontliner pass=0 moved_ok=0/1 on_nav=0/1`.
- With the final watchdog on the broken map: `stalls=13`, `move stalled ... pawn on navmesh: NO`. Still pass=0: on_nav=0/8, navmesh dropped.
- PASS after (final build): `tr_goblin_pack pass=1 8/8 moved, on_nav 8/8, attacks=12`; arena `goblin_pack pass=1 moved_min_cm=673 engaged=8/8 attacks=13`; `duel_frontliner pass=1 moved=1478 attacks=4`.
- `review_probe_check.ps1` on all 5 stations → `PASS - 5 station(s)`. REVIEW_PROBE_NAV has 0 zero-size volumes on all 4 station maps. L_DungeonGym and L_MiniDungeon have no probe (no creature station).
- window_watch (scope: this agent) over packaging, cooking, every game run and ffmpeg → `WINDOW_WATCH new_visible=0 other_visible=0`.
- run_checks -Logic → 37/37 PASS. run_checks -Render → 7/7 PASS on the second run. The first run failed on a stall warning, now Display. A 1009x546 capture flake did not repeat.
- After b288ed7 (repackaged): review_probe_check -FramesStations 1,2 -FramesView inspect → `PASS - 5 station(s)`; goblin_pack `pass=1 moved_min_cm=655 engaged=8/8 attacks=15/1 head_min_cm=35`, duel `pass=1 moved_min_cm=1474 attacks=4/1`; every station logs `[AshenHUD] dev overlays hidden` and READY `(0 problem(s))`. run_checks -Logic → 37/37 PASS. window_watch → `new_visible=0 other_visible=0`. Clean captures: Saved/QA/RB2Goblins/0*_inspect_clean.mp4.
- CI repo-checks run 49488322138 → success. check_repo → OK, 0 problems. test_review_manifest → 36 checks OK. test_check_repo → 21/21.

Not checked:
- Foot sliding: the 10 fps frames can't show it. Sound (d): off, content not landed.
- The READY overlay check was not seen failing on a build with overlays on (the logic is a one-flag compare; the unit test covers the -ReviewHub parse). run_checks -Render not rerun for b288ed7 (normal PIE has no -ReviewHub, so overlays draw as before).

Known problems / still broken:
- Q3 not gated: ShivStab lunges and staggers drop goblin heads to 35–45 cm, and component pitch is always 0.0. So the dive is in the clip pose, not the actor. min_head_height_cm 30 (goblins) and 80 (knight) are my new thresholds, for Kael and Tychus to set.
- The shaman's cinderball knocks down its own goblins ("KNOCKED DOWN - EXECUTE!" in the captures), and sometimes it does not cast in 10 s.

Needs from Hayden:
- nothing now; captures go to him after Tychus.

Next step:
- Tychus: Saved/QA/RB2Goblins/*_inspect_clean.mp4. Noticed, not touched: the arena sky above the walls renders black. Kael: e8c1e0c (nav) and AshenReviewSubsystem probe.
