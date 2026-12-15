## 2026-12-14 — Claude — Goblin locomotion grounding, code side   (branch: fix/goblin-locomotion-grounding, commits: 513fda3..HEAD)

Status: Checked (mechanics). Lands only with Tychus's art/wave1-goblin-skitter-loco (John, option A).

Changed:
- `Config/Animation/Goblin_Locomotion.json`: one source for clip speed (measured from foot tracks), foot-down times, blend-space samples, max play rate 1.5, AI reference clips.
- `AshenEnemyAnimBuilder.cpp`: BS_Goblin_CombatLocomotion samples from the JSON (no hardcoded speeds); ABP_Ashen_Goblin wires LocoBlendSpeed/LocoPlayRate and gets the per-heading top-speed ring as class defaults. Exact pin names (old substring "Y" also matched "PlayRate").
- `AshenEnemyAnimInstance`: LocoPlayRate = clamp(speed / top sample, 1, 1.5); Enemy3P unchanged (empty table → rate 1).
- `tools/ue5_apply_locomotion_markers.py --creature <Id>` (Kael gate: no per-creature tools): sync markers from `<Id>_Locomotion.json` `sync_markers`; args via `ASHEN_SCRIPT_ARGS` or argv; idempotent, `--mode verify`.
- `AshenLocomotionDataTests.cpp` + `tools/expected_tests.txt` (`[RULE-5 REVIEW]` rename): for every `*_Locomotion.json`, blend space/ABP match it (`Anim.LocomotionData`); each `ai_speed_reference` archetype's walk/chase and rallied chase <= clip speed x 1.5 (`AI.LocomotionSpeedsWithinClipPlayRate`).

Checked (command → result):
- Scratch audit (anim-weight-metrics grader, light class 0.80-1.35): forward ratio Walk_F 2.33 → 1.00, Run_F 2.82 → 1.00 (by construction).
- `run_checks.ps1 -All -SkipBuild` (UBT built separately: `Result: Succeeded`) → Logic `Passed=37, Expected=38, Failed=1` (speed test, then named GoblinSpeedsWithinClipPlayRate, intended: 455/690/842 cm/s vs carry 180/366); Render `PASS (7/7)`.
- Marker tool on main clips: `LOCO_MARKERS_OK creature=Goblin mode=apply clips=16 markers=128`; verify (argv) OK; verify on unmarked clips → rc=1 RuntimeError. Marked clips discarded.
- Renamed tests after rebuild: `LocomotionData` Success; `LocomotionSpeedsWithinClipPlayRate` Fail (intended, 6 lines: 455/690/410/610/842/744 vs 180/366).
- `python tools/check_repo.py` → `0 problems`.

Not checked:
- Locomotion in live PIE: `vt2_harness.py --scenarios Goblin` gives only 19 moving frames, no planted frame outside a montage; slide max 14.13 → 16.65 cm/frame comes from attack frames. Prowl/rally not captured.
- Sync markers in the blend space (not committed; they go on Tychus's clips). Hayden live feel.

Known problems / still broken:
- At today's AI speeds goblins still float (est. capsule/feet 2.76 → 1.67). Clips must carry walk ≥ 303, run ≥ 460 cm/s.
- Rally (John, option a): 1.22 was our number, not Hayden's (his call is only "slightly faster than a Lv1 player"); at the 1.5x cap 690 x 1.22 = 842 needs a 561 cm/s run. Drop to 1.06 (≈735 cm/s, needs run ≥ 488) once Tychus's run is measured, else the largest value the test allows (2 dp), set from data. Pending; DECISIONS.md updated.
- Main clips: Walk_* foot slide 32-42 cm, Run_B 22 cm (Tychus). The anim-weight-metrics grader parses blend-space speeds from C++; it must read this JSON instead.

Needs from Hayden:
- Nothing now.

Next step:
- When Tychus's clips land: re-measure, update the JSON, rebuild BS/ABP, apply markers, rerun tests + capture.
