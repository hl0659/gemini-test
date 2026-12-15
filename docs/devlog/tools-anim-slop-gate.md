## 2026-12-14 — Claude — Animation slop gate, phase A (offline clip metrics)   (branch: tools/anim-slop-gate, commits: 8e823d6..HEAD)

Status: Checked (measurement only; no animation asset changed; `[RULE-5 REVIEW]` thresholds/judge files need Kael + Tychus)

Changed:
- `Config/QA/anim_slop_thresholds.json`: Tychus's thresholds; 8 graded in phase A, grip drift parked under `_phase_b_not_built` (Kael S1). `_builder_*` keys are my interpretation calls. Also holds the phase B plug-in notes.
- `Config/QA/visual_harness_presets.json`: `anim_slop` sets `arming_sword_1p` (DA combo nodes) and `ash_hound` (a4 clips; fails closed on main).
- `tools/ue5_sample_anim_clips.py`: headless, read-only 60 FPS sampler. Reuses the camera rig and phase mirror from `ue5_export_1p_swing_path.py`.
- `tools/anim_slop_metrics.py` + `tools/test_anim_slop_metrics.py` (CI): pure-numpy metrics, with one planted defect per metric.
- `tools/visual_harness.py`: `--anim-slop[-only] --anim-sets`. Same runner and morning-report page. Exits 1 on FAIL, missing clip or NaN.

Checked (command → result):
- `python tools/test_anim_slop_metrics.py` → `[ANIM_SLOP_TESTS] OK - 47/47 checks passed`. Loosening any metric's threshold makes the tests fail.
- `python tools/visual_harness.py --anim-slop-only --run-ue --anim-sets arming_sword_1p,ash_hound` → `[ANIM_SLOP] FAIL - sets=2 clips=25 fail=18 warn=2 errors=0`.
- `A_AshHound_Idle` FAIL: front toe raw Z −3.05 cm (−5.3 cm vs ref pose). `A_AshHound_Run_F` FAIL: front paws hover +6.5/+7.9 cm vs ref pose.
- `.\tools\run_checks.ps1 -Logic -SkipBuild` → `[TESTS] PASS (36/36 logic tests ...)`. `python tools/check_repo.py` → `0 problems`.

Not checked:
- Phase B PIE checks incl. grip drift (not built; 1P clips have no finger animation, so grip can't vary offline). Hound grades after S1 reuse the earlier hound samples (grader-only change for them). Hound clips were sampled from a scratch copy of a4's blobs, deleted afterwards. a4 untouched.

Known problems / still broken:
- All 7 sword nodes FAIL rotation_snap because of the source keys: L3 `hand_r` turns 90° in one step, Push twist bones ~89°, and heavy hold makes Active play 4× faster.
- Pure-axis labels fail diagonal slashes (L1 52°, H2 46°). Contact is measured against the reference-pose bone height; raw Z is shown too.

Needs from Hayden:
- Nothing now. Tychus rules on the `_builder_*` interpretations. Hayden sees the thresholds in the Review Build.

Next step:
- Kael gate review. Then Tychus rules on the interpretations before any clip is re-authored against these numbers.
