## 2026-12-15 — Builder (Claude) — RB3 mini dungeon start: flat floor, pack 10-15 m ahead   (branch: fix/rb3-mini-crowding, commits: e7cb859..e017ac6)

Status: Checked

Scope (Hayden, via John): swarming is fine. No hold-back/queue change, no crowd cap, no crowding limit. Only the player start, a
t=0 spawn check in the probe, and 1P captures. The view-crowding count was never written, so it was dropped.

Cause: ReviewStartAtGoblinRoom put the player 60 cm inside the Deep Crypt doorway. The stairwell's 4-goblin landing pack
stood 2.1 m behind and the 12-goblin crypt pack 6 m ahead. No spot in that 12 m room is 10 m clear of both.

Changed:
- e7cb859: merge fix/goblin-melee-allies @ 18cb5f5 (gated).
- 7264649 AshenReviewSubsystem/AshenReviewManifest (+tests, review_manifest.py): at the first sample the probe logs
  REVIEW_PROBE_SPAWN (floor slope under the player, nearest living enemy in any room). Two new probe keys, off by default
  (spawn_max_slope_deg 90, spawn_min_enemy_cm 0). -ReviewDemo=advance walks the player at the nearest enemy.
- bff6ea6 [RULE-5 REVIEW]: mini_dungeon enables spawn_max_slope_deg 5 and spawn_min_enemy_cm 800. New thresholds, none loosened.
- 6f8733c AshenDungeonGameMode::ReviewStartAtGoblinRoom: a fixed 1 m grid search per same-floor pack of >= MinGoblins.
  A start must have a floor <= 3 deg with a flat 1 m patch, on the pack's level, with no capsule overlap, on the navmesh.
  Every living enemy must be >= 10 m away, the pack <= 15 m away, >= half the pack in sight, with a full nav path to it.
  It faces the pack. No candidate -> error, no fallback. Seed 1337 -> Vault Approach in front of the Boss Vault.
- e017ac6 AshenDungeonLayoutGenerator (Boss Vault encounter): back-row spawns x 330/350 -> 230/250. One goblin started
  on the 26 cm BossDaisStep edge (x 300) and perched there (probe floor gap 26.6 / 27.0 cm). John's call: fix the content.
  Station 5 card text now names the Vault Approach start.
- Hotspots: none touched (AshenTestRoomGameMode, AshenEnemyCharacter, Anim/AIBuilder, shared tests unchanged).

Checked (command -> result):
- Old spawn, packaged: review_probe_check -Stations 5 -> FAIL; `spawn_slope_deg=0.0/5 spawn_enemy_min_cm=210/800`.
- Fixed, packaged (E:\AshenReview\mini-crowding\Current), all stations twice -> `PASS - 5 station(s)` both runs.
  mini_dungeon: `pass=1 creatures=12/6 grounded=12/12 floor_gap_max_cm=2.2 body_pitch_max_deg=72.3/75 crowded_p90=2/2
  spawn_slope_deg=0.0/5 spawn_enemy_min_cm=1089/800` (run 2 the same start, body pitch 72.6).
- Captures, -FramesStations 5 -FramesView 1p -FramesSec 14 -RecordAudio, idle and -Demo advance -> PASS, 421 frames each;
  mp4 30 fps, 14.0 s video / 14.0 s AAC.
- python tools/test_review_manifest.py -> `OK - 41 checks`; check_repo -> `OK ... 0 problems`; check_lfs_diff -> `0 problems`.
- tools/run_checks.ps1 -Logic -> `[BUILD] PASS`, `[TESTS] PASS (39/39 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- window_watch (scope: this agent) over -Logic and the mp4 encodes -> `WINDOW_WATCH new_visible=0 other_visible=0`.
- CI repo-checks on e017ac6 -> success.

Not checked:
- Seeds other than 1337. The search returns an error if a seed has no valid start; it was not run on other seeds.
- Real play of the vault after the spawn move, beyond the two probe runs and the captures.
- window_watch began after the capture runs started, so it covers -Logic and the mp4 encodes but not the start of the captures.

Known problems / still broken:
- One goblin lies on the floor at t=0 in the idle capture (an idle pose?). Its gap was 2.2 cm. Not judged.
- The shamans render bright white near the dais in the advance capture. Not judged (Tychus).

Needs from Hayden:
- Sign-off on the [RULE-5 REVIEW] thresholds (bff6ea6) and the Boss Vault spawn move (e017ac6).

Next step:
- Kael gates the code. Tychus reviews E:\AshenReview\mini-crowding\Captures\5_mini_dungeon_1p_{idle,advance}.mp4.
