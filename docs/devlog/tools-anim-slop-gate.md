# Devlog — tools/anim-slop-gate

## 2026-12-14 — Claude — Animation slop gate, phase A (offline clip metrics)   (branch: tools/anim-slop-gate, commits: see `git log main..tools/anim-slop-gate`)

Status: Checked (measurement tooling only; no animation asset changed; thresholds are Tychus's, flagged `[RULE-5 REVIEW]`)

Changed:
- `Config/QA/anim_slop_thresholds.json`: Tychus's 9 thresholds, single source. `_builder_*` keys are my interpretations (see below).
- `Config/QA/visual_harness_presets.json`: `anim_slop` block, clip sets `arming_sword_1p` (combo nodes from `DA_Weapon_ArmingSword`) and `ash_hound` (a4 clips; fails closed on main).
- `tools/ue5_sample_anim_clips.py`: headless read-only sampler at 60 FPS game time; reuses the camera rig and phase mirror from `ue5_export_1p_swing_path.py`.
- `tools/anim_slop_metrics.py`: pure-numpy math for all 9 metrics. `tools/test_anim_slop_metrics.py`: planted-defect tests (in CI).
- `tools/visual_harness.py`: `--anim-slop` / `--anim-slop-only` / `--anim-sets`; same runner, same morning report page.
- `.github/workflows/repo-checks.yml`: test step + numpy/Pillow install; new judge files added to the Rule-5 tripwire.

Checked (command → result):
- `python tools/test_anim_slop_metrics.py` → `[ANIM_SLOP_TESTS] OK - 49/49 checks passed`. I loosened each metric's threshold in memory and the tests failed every time.
- `python tools/visual_harness.py --anim-slop-only --run-ue --anim-sets arming_sword_1p,ash_hound` → `ANIM_SLOP_SAMPLE_OK` for both sets, then `[ANIM_SLOP] FAIL - sets=2 clips=25 fail=18 warn=2 errors=0` (exit 1).
- Ash Hound: `A_AshHound_Idle` FAIL (front toe raw Z −3.05 cm, −5.3 cm vs ref pose). `A_AshHound_Run_F` FAIL (front paws +6.5/+7.9 cm hover vs ref pose, raw 8.7/10.2).
- `.\tools\run_checks.ps1 -Logic -SkipBuild` → `[TESTS] PASS (36/36 logic tests ...)`. Built earlier in the session with `run_checks.ps1 -SkipTests` → `[BUILD] PASS`.
- `python tools/check_repo.py` → `[CHECK_REPO] OK ... 0 problems`.

Not checked:
- Live PIE (phase B). No visual pass is claimed, and Hayden/Tychus have not judged the clips.
- Hound clips were sampled from a scratch copy of a4's `.uasset` blobs, put in an untracked `Content/Art/Animations/AshHound/` and deleted afterwards. The a4 branch was not touched.

Known problems / interpretation calls for Tychus:
- All 7 sword nodes FAIL `rotation_snap`. The snaps come from the source keys: L3 `hand_r` turns 90° in one 19 ms step, and Push twist bones turn ~89°. H1/H2 heavy hold: Active plays 4× faster after the apex hold.
- `direction` uses pure-axis labels. Diagonal slashes (L1 52°, H2 46°) fail against ±X. Tychus should decide whether labels need a diagonal vector.
- Contact is measured against the reference-pose bone height (needed for humans, where the ankle bone sits ~8 cm up). The raw Z is shown next to it in the report.
- In-place walk/run slide: a rigid ground motion (vx, vy, yaw) is fitted to all planted samples. Absolute slide against capsule speed is phase B.
- Thrust is exempt from edge-lead. Wind-up uses the last Windup frame. Grip drift checks the mesh socket against `socket_contract.json`: it reads 0.0 because the socket is rigid on `hand_r`, so this catches contract drift, not IK slip.
- Overlap found, not touched: `visual_harness.py` and `vt2_harness.py` each resolve `UnrealEditor-Cmd` and run their own PIE capture runner.

Phase B plug-in points (not built):
- Crab-slide (heading vs velocity > 35° for ≥ 0.25 s at ≥ 50 cm/s) and camera near-plane penetration > 0.5 cm: new rows in `visual_harness_measurements.json` from `AshenPIE.VisualHarnessTier1`, graded in `grade_visual_harness`.
- Crosshair occlusion (centre 15% cone in GuardIdle/Windup): a pixel mask on the PIE preset shots, also graded in `grade_visual_harness`. Thresholds go in `anim_slop_thresholds.json`.

Needs from Hayden:
- `[RULE-5 REVIEW]` sign-off on the thresholds file, presets, CI and the new judge files. Tychus's decision on the interpretation calls above.

Next step:
- Kael gate review. Then Tychus rules on the `_builder_*` interpretations before any clip is re-authored against these numbers.
