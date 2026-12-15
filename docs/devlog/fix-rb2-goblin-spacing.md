## 2026-12-15 — Builder (Claude, Kael item 52) — goblin face-down pitch, spacing and circling   (branch: fix/rb2-goblin-spacing, commits: 1ec55bd..HEAD)

Status: Unverified (visual). Code is Checked (-Logic, -Render). The pack probe passes only some runs (see Known problems).

Changed:
- Probe (AshenReviewSubsystem, manifest): body pitch (component pitch, root tilt, pelvis->head lean) and head height every frame; pack spacing, crowding, stand-still and yaw error every 0.1 s; new mini_dungeon station (ReviewStartAtGoblinRoom: seed 1337 room 5, 12 goblins). Frame runs use a fixed 0.025 s step for 20 fps of game time; the inspect camera moves into the room when a wall is behind the player.
- Q3: the cause is the clip, not code or root motion. AM_Goblin_ShivStab lean is 88 deg and head 35 cm at montage 0.76 s (frame ~23 @30; source AS_KnifeStrike ~5.71 s); component pitch and root tilt are 0.0 throughout. Guard: ShivStab is unbound from the goblin VP (886d658). Art lane: re-author the clip.
- Q4: Director slots are checked on the navmesh, spaced, and blocked/re-picked on a partial path. FAshenPackSkirmishTuning (archetype data, on for GoblinSwarmer):
  - ring 3.0-6.8 m per goblin with seeded orbit, flip and feint timers;
  - push off packmates, Detour separation, stuck breaker;
  - an unreachable or partial-path target means circle, not park;
  - loose facing (own offset, lag, movement lean); snap only in windup.
  Speeds are not raised.
- [RULE-5 REVIEW] dc4e0ab mini_dungeon min_moved 300->0, engage 450->800. 6ce2194 goblin VP variant-count tests (ShivStab unbound). 04f8449 a creature defeated mid-probe is not "lost"; posture-broken (groggy) poses are skipped like knockdown.

Checked (command → result):
- FAIL before (old AI + new probe, uncooked -game): goblin_pack `body_pitch_max_deg=67.4/75 spacing_median_cm=123/120 crowded_p90=2/2 facing_median_deg=2.9/10`; mini_dungeon `body_pitch_max_deg=88.4/75 spacing_median_cm=98/120 crowded_p90=6/2 facing_median_deg=1.3/10`.
- Packaged at 66348e2: `review_probe_check` → `PASS - 5 station(s)` (goblin_pack spacing 218, crowded 1, idle 0.8, facing 23.7, body 67.9; mini_dungeon 149 / 2 / 1.1 / 21.9 / 67.7).
- Packaged at 04f8449: `FAIL - 2 of 5 station(s)`. goblin_pack `engaged=7/8`; mini_dungeon `spacing_median_cm=114/120 crowded_p90=3/2`. Capture run: goblin_pack `idle_max_s=2.3/2.0`, mini_dungeon PASS.
- run_checks -Logic → `PASS (38/38 ...)`; -Render -SkipBuild → `PASS (7/7 ...) FPS=84.1`; check_repo OK; test_review_manifest `38 checks`; check_lfs_diff `0 problems`; window_watch `new_visible=0`.

Not checked:
- Visual read by Tychus/Hayden. Captures: Saved/QA/GoblinSpacing/captures/*.mp4 (20 fps, inspect camera; local only). I see a loose arc and mixed facing, no square-on row. The arena pack stays mostly in front of the player; the room is a dense, milling mob, not clear flanking.
- CI result at push time — see the PR checks.

Known problems / still broken:
- The pack metrics are flaky near the thresholds. Mini-dungeon crowding is at the two-attempt cap: the player at the doorway halves the strike ring and committers stack. Next idea: gate commits on free strike positions.
- Arena: occasional 2.3 s idle in a committed slot, and an outer-ring goblin not engaging in 10 s.
- Goblins die mid-probe with the player idle (1-2 per mini-dungeon run, also with the old AI; likely shaman Fireball splash). Noticed, not touched.
- Goblin locomotion lean is up to ~73 deg (montage None), close to the 75 deg threshold.

Needs from Hayden:
- nothing yet (Tychus first).

Next step:
- Kael: decide the three [RULE-5 REVIEW] commits and the crowding fix (strike-position gate) vs the thresholds.
