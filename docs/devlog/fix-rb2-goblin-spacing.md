## 2026-12-15 — Builder (Claude, Kael item 52, gate round 2 of 2) — goblin pitch, spacing and pack circling   (branch: fix/rb2-goblin-spacing, commits: 1ec55bd..HEAD)

Status: Checked (code: -Logic, -Render; packaged probe 5/5 on two runs in a row). Visual: Unverified (Tychus, then Hayden).

Changed:
- Round 1 (Kael-approved): the probe pitch/pack metrics and mini_dungeon station; AM_Goblin_ShivStab clip is the pitch cause (unbound in 886d658, art lane re-authors it); nav-checked Director slots; data-driven FAshenPackSkirmishTuning.
- Director (d80f2f1): `RequestEngage` caps engagers per target (MaxEngagers 3, and at most half the nav-open strike positions — 2 in the mini-dungeon doorway). Each engager gets a free, reachable strike position spaced from the others. `RequestOrbitSector` spreads the waiting goblins by angle all round the target; the 30 deg front cone goes to engagers when the rest still get 25 deg each. Inner and outer ring bands alternate.
- StateTree (88a448a): only engagers may attack. An engager strikes 1-3 times or for up to 6 s, then hands its place back (2-4 s cooldown) and the next goblin swaps in. Everyone else sways round its own sector 4-7 m out and feints. A goblin still for 0.5 s walks to a nearby reachable point. The old front/flank commit code is deleted.
- Probe (c7b8216, reporting only): deaths, killed_by, hits by source, engager counts, crowded_by_state, floor_gap_at; high inspect camera; `-FramesSec` for 15 s captures.
- [RULE-5 REVIEW] c528071: posture sampling also skips the Groggy montage. A guard bash that does not break posture still plays the groggy kneel (AshenEnemyCharacter.cpp:1632) while IsPostureBroken() is false. Earlier: dc4e0ab, 6ce2194, 04f8449.

Checked (command → result):
- Packaged run 1: `review_probe_check -ExePath Saved\PackageTest\Current\AshenSpire.exe` → `PASS - 5 station(s)`
  - goblin_pack: spacing 277/120, crowded 0/2, idle 0.5/2.0, facing 26.3, engagers 3
  - mini_dungeon: 147 / 1 / 0.7 / 17.7, engagers 2
- Packaged run 2: → `PASS - 5 station(s)`
  - goblin_pack: 270 / 0 / 0.6
  - mini_dungeon: 155 / **2/2** / 0.9
- Capture run, 15 s at 20 fps from the inspect camera: `PASS - 2 station(s)` (301 frames each).
- run_checks: `-Logic -SkipBuild` → `PASS (38/38 ...)`; `-Render -SkipBuild` → `PASS (7/7 ...)` FPS 87.5. check_repo OK; test_review_manifest 38 checks; check_lfs_diff 0 problems; window_watch `new_visible=0`.

Not checked:
- Visual read by Tychus/Hayden. Captures (local only): Saved/QA/GoblinSpacing/pkg2_capture/{01_goblin_pack,05_mini_dungeon}.mp4.
- My read: the arena reads as a pack hunting — 2-3 at the player, the rest spread round at range on all sides. The mini dungeon has gaps and no clump, but 15 goblins in one room still looks busy. Its engagers sit below the in-room camera.

Known problems / still broken:
- Mini-dungeon crowded_p90 hits its threshold (2/2) in about half the runs. That is one touching pair, mostly orbit and engaged states.
- Goblins die with the player idle: 0-1 per station, in 5 of 6 packaged runs. 4 deaths were goblin melee (Swarmer melee has no team filter, AshenCombatComponent.cpp:1989); 1 was the shaman spell. Not touched (friendly-fire design is with John).
- The groggy kneel plays on a non-breaking guard bash (pre-existing).

Needs from Hayden:
- nothing yet (Tychus first).

Next step:
- Kael: decide on c528071 [RULE-5 REVIEW] and the melee friendly-fire question; Tychus: read the two captures.
