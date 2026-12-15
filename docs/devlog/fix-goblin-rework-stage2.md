## 2026-12-15 — Claude (Builder) — Goblin rework Stage 2 (WIP, stopped for the day)   (branch: fix/goblin-rework-stage2, commits: d52984d..HEAD)

Status: Unverified (code built; assets regenerated; no tests, gates or footage run yet)

Changed:
- Merges (--no-ff): d52984d fix/goblin-locomotion-grounding @ cd1d43b; 89c21d6 tools/anim-weight-metrics @ ebc72ea; aeff689 art/wave1-goblin-skitter-loco @ 8a67062.
  Conflicts: repo-checks.yml (kept both), CODEBASE_MAP.md (both), ue5_sample_anim_clips.py (lib sampler + weapon track + locomotion clip list), DA_Archetype_GoblinShaman (regenerated).
- 3fd6534 check_repo after merges (hidden git launches, stale map line).
- 0d9e911 AI prowl/chase speeds from Goblin_Locomotion.json via the loader; 06d1590 + f2b986d turn in place (archetype data, character, AIController); bcde3e2 attack blend-in 0.14 s.
- [RULE-5 REVIEW] 5757828 new test AshenCombat.AI.GoblinTurnInPlaceSelection; 1c2d007 drop "goblin faster than player" asserts, add speed == clip speed.
- 441b678 review demo `strafe`; 2e4ab72 DECISIONS speed superseded.
- 864b616 imported 21 clips, re-measured, regenerated BS/ABP/montages/archetypes (builder resaves of unrelated assets reverted).

Checked (command → result):
- run_checks.ps1 -Logic -SkipTests (build) → `Result: Succeeded`.
- measure_locomotion.py --creature Goblin --write --run-ue → `MEASURE_LOCOMOTION_OK creature=Goblin mode=write clips=16` (Walk_F 232.0, Run_F 369.9 cm/s).
- ue5_apply_locomotion_markers → `LOCO_MARKERS_OK creature=Goblin mode=apply clips=16 markers=32`; anim foundation / AI assets OK lines.
- check_repo → `0 problems`; check_lfs_diff → `39 valid pointer(s) ... 0 problems`.

Not checked:
- run_checks -Logic tests, slop/weight on the 21 clips, CI, package, probes, footage — stopped for the day.

Next step:
- run_checks -Logic; anim audit on goblin_swarmer; package to E:\AshenReview\goblin-rework\Current; probes x2; side-by-side footage.
