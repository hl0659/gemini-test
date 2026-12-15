## 2026-12-14 — Claude — Goblin locomotion grounding, code side   (branch: fix/goblin-locomotion-grounding, commits: 513fda3..HEAD)

Status: Checked (mechanics). Lands only with Tychus's art/wave1-goblin-skitter-loco (John, option A).

Changed:
- `Config/Animation/Goblin_Locomotion.json`: one source for clip speed (measured from foot tracks), foot-down times, blend-space samples, max play rate 1.5, AI reference clips.
- `AshenEnemyAnimBuilder.cpp`: BS_Goblin_CombatLocomotion samples from the JSON (no hardcoded speeds); ABP_Ashen_Goblin wires LocoBlendSpeed/LocoPlayRate and gets the per-heading top-speed ring as class defaults. Exact pin names (old substring "Y" also matched "PlayRate").
- `AshenEnemyAnimInstance`: LocoPlayRate = clamp(speed / top sample, 1, 1.5); Enemy3P unchanged (empty table → rate 1).
- `tools/ue5_apply_goblin_locomotion_markers.py`: Foot_L_Down/Foot_R_Down sync markers from the JSON; idempotent, verify mode.
- `AshenGoblinLocomotionTests.cpp` + `tools/expected_tests.txt` (2 added): blend space/ABP match the JSON; AI speeds <= forward clip speed x 1.5.

Checked (command → result):
- Scratch audit (anim-weight-metrics grader, light class 0.80-1.35): forward ratio Walk_F 2.33 → 1.00, Run_F 2.82 → 1.00 (by construction).
- `run_checks.ps1 -All -SkipBuild` (UBT built separately: `Result: Succeeded`) → Logic `Passed=37, Expected=38, Failed=1` (GoblinSpeedsWithinClipPlayRate, intended: 455/690/842 cm/s vs carry 180/366); Render `PASS (7/7)`.
- Marker tool on main clips: `GOBLIN_LOCO_MARKERS_OK mode=apply clips=16 markers=128`, verify OK; verify on unmarked clips → rc=1. Marked clips discarded.
- `python tools/check_repo.py` → `0 problems`.

Not checked:
- Locomotion in live PIE: `vt2_harness.py --scenarios Goblin` gives only 19 moving frames, no planted frame outside a montage; slide max 14.13 → 16.65 cm/frame comes from attack frames. Prowl/rally not captured.
- Sync markers in the blend space (not committed; they go on Tychus's clips). Hayden live feel.

Known problems / still broken:
- At today's AI speeds goblins still float (est. capsule/feet 2.76 → 1.67). Clips must carry walk ≥ 303, run ≥ 460 cm/s; rally (690 x 1.22) needs 561, above Tychus's planned 465-490 (sent to John).
- Main clips: Walk_* foot slide 32-42 cm, Run_B 22 cm (Tychus). The anim-weight-metrics grader parses blend-space speeds from C++; it must read this JSON instead.

Needs from Hayden:
- Nothing now (rally speed vs clip, via John).

Next step:
- When Tychus's clips land: re-measure, update the JSON, rebuild BS/ABP, apply markers, rerun tests + capture.
