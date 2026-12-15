## 2026-12-15 — Claude — Goblin locomotion grounding, code side   (branch: fix/goblin-locomotion-grounding, commits: 513fda3..HEAD)

Status: Checked (code + measurements). Visual: needs Tychus gate, then Hayden live PIE. Lands with art/wave1-goblin-skitter-loco (merged here at b2d024f, 4813b1c).

Changed:
- `Config/Animation/Goblin_Locomotion.json`: re-measured on Tychus's clips. Speed = median planted-foot speed (no-slide capsule speed); foot-down = first frame in the 2.5 cm planted band. `rally_move_speed_multiplier` 1.06.
- `AshenEnemyAnimBuilder.cpp` / `AshenEnemyAnimInstance`: blend space + ABP play-rate ring from the JSON; LocoPlayRate in [1, 1.5].
- `AshenEnemyAIBuilder.cpp`: Shaman RallyMoveSpeedMultiplier read from the JSON (was C++ 1.22; missing key fails Validate).
- Assets: BS_Goblin_CombatLocomotion, ABP_Ashen_Goblin, Foot_L_Down/Foot_R_Down on 16 clips (no keys changed), DA_Archetype_GoblinShaman.
- `tools/ue5_apply_locomotion_markers.py --creature <Id>`; `AshenLocomotionDataTests.cpp` (every `*_Locomotion.json`).
- Kael S1: `tools/measure_locomotion.py --creature <Id> --write|--check [--run-ue]` + `tools/lib/locomotion_measure.py` on `ue5_sample_anim_clips.py` dumps (set `goblin_locomotion`); `tools/test_locomotion_measure.py` in CI. anim_weight_metrics should import `locomotion_measure` later (not touched here).
- Kael S2: one loader `AshenLocomotion::LoadLocomotionData(<Id>)` (`AshenEditor/Private/AshenLocomotionData.h/.cpp`) used by both builders; fail-closed kept.
- `[RULE-5 REVIEW]` 6f640e8 additive only (sampler set + CI step; tripwire paths).
- `[RULE-5 REVIEW]` f063d12 (test rename) and 8433891 (Shaman rally test: multiplier == archetype data, > 1.0, was > 1.15).

Checked (command → result):
- Speeds Walk_F 327.9, Run_F 488.0 cm/s; Tychus 315.3 / 476.3 (+4.0% / +2.5%). 11 of 16 clips are > 2% above his (max +4.9% Run_R). Contact frames identical (walk f0/f14, run f0/f13). foot_backward_speed reads 15-25% low on these short stances (Run_F 385).
- Audit (light, 0.80-1.35): stride ratio Walk 1.11-1.22, Run 1.26-1.34, all PASS (was 2.24-4.72). Foot slide 0.9-2.7 cm PASS (was 32-42 on walk). Bob 2.00/stride.
- `LOCO_MARKERS_OK creature=Goblin mode=apply clips=16 markers=32`, then verify OK.
- `run_checks.ps1 -Logic -SkipBuild` → `PASS (38/38 logic tests succeeded ...)` (UBT `Result: Succeeded`). `check_repo.py` → `0 problems`.
- S1/S2: `measure_locomotion.py --creature Goblin --write --run-ue` → `MEASURE_LOCOMOTION_OK ... mode=write clips=16`; 3 speeds moved 0.1 cm/s (Walk_FR, Run_B, Run_FR, rounding), reverted, `--check` → `MEASURE_LOCOMOTION_OK creature=Goblin mode=check clips=16`. `test_locomotion_measure.py` → `LOCOMOTION_MEASURE_TESTS_OK checks=22` (fails on loop-frame and median->mean mutations). UBT after S2 `Result: Succeeded`; `run_checks.ps1 -Logic -SkipBuild` → `PASS (38/38 logic tests succeeded, ...)`.
- Offscreen capture `AshenCapture.VT2Feel.Goblin` (-RenderOffscreen) → Success, 150/150 frames; modelled capsule/feet ratio on moving frames 1.00 (was 2.76).

Not checked:
- `run_checks -Render`: waits for polite-unreal-jobs (offscreen render runner).
- Builders not re-run after S2 (C++ move only, JSON values unchanged): asset output of the shared loader not compared; the data tests compare built assets to the JSON.
- Locomotion slide in PIE: the Goblin capture has 19 moving frames, none planted outside a montage; its slide max 12.01 cm/frame comes from attack frames. Prowl and rally not captured. Hayden live feel.

Known problems / still broken:
- Rally margin is thin: 690 x 1.06 = 731.4 vs carry 732.0. A Run_F re-measure below 487.6 fails the speed test.
- tools/anim-weight-metrics reads blend-space speeds from C++ and uses foot_backward_speed. It should read this JSON and a planted-foot speed.

Needs from Hayden:
- Live PIE feel of goblin walk/chase/rally after Tychus's gate.

Next step:
- Tychus visual gate on Saved/QA/GoblinLoco/final; Kael final code gate; -Render once offscreen runner lands.
