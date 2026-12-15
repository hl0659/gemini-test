## 2026-12-14 — Claude — Full slop audit + weight metrics ("floaty" detection)   (branch: tools/anim-weight-metrics, commits: see `git log origin/tools/anim-slop-gate..`)

Status: Checked (measurement only; no animation asset changed; no slop threshold changed; weight thresholds all null)

Changed:
- `Config/QA/anim_slop_thresholds.json` `[RULE-5 REVIEW]`: new `weight_metrics` block: null thresholds per weight class (light/medium/heavy), player reference bones, builder measurement params for Tychus to confirm. Existing thresholds untouched (additions only).
- `Config/QA/visual_harness_presets.json`: 6 new sets (`john_1p_other`, `goblin_swarmer`, `goblin_shaman`, `enemy3p_humanoid`, `john_mocap_baseline`, `highland_troll`) with roles, feet, weapon, weight class, calibration label; `audit_sets`.
- `tools/ue5_sample_anim_clips.py`: also samples weapon grip/head (visual profile or `weapon_mesh`), mesh top Z, player reference pose.
- `tools/anim_slop_metrics.py`: `grade_weight` (8 metrics + 1P hand dip), report formatters. `tools/visual_harness.py`: `--anim-audit` (report-only).
- `tools/test_anim_weight_metrics.py` + `repo-checks.yml`: planted-defect test per metric (CI).

Checked (command → result):
- `python tools/test_anim_weight_metrics.py` → `[ANIM_WEIGHT_TESTS] OK - 52/52 checks passed`. Breaking stride speed or facing → 3 checks fail.
- `python tools/test_anim_slop_metrics.py` → `[ANIM_SLOP_TESTS] OK - 70/70 checks passed`. `python tools/check_repo.py` → `0 problems`.
- `python tools/visual_harness.py --anim-audit` → `Checked (report-only) - sets=7 clips=205 slop_fail=78 slop_warn=15 errors=0`.
- `run_checks.ps1 -Logic -SkipBuild` → `Passed=36, Expected=36, Failed=0` but verdict FAIL on 1 log warning (HTTP probe to google.com timed out). Build: UBT `Result: Succeeded` (run_checks build step blocked by another worker's editor).

Not checked:
- Live PIE. In-game speed is the blend-space value read from `AshenEnemyAnimBuilder.cpp`. ABP play-rate scaling not checked.
- Torso capsule is a simplification (pelvis→neck, radius = half shoulder width; arms/head don't occlude). Eye height = John's head bone.
- Root vertical acceleration is 0 everywhere (every clip is in place). Stride ratio reads high on back/side clips even for mocap.
- FAB vault / engine mocap: `ASHEN_FAB_VAULT` unset. Baseline = in-repo mocap (GASP locomotion + 1H Sword&Shield, on John).

Known problems / still broken:
- Mocap baseline fails existing foot_slide on 17 of 67 clips; the slide gate may be too strict for directional in-place loops (Tychus).
- Troll clips sampled from a scratch export of a4 blobs, deleted afterwards. a4 untouched. On main, `highland_troll` fails closed.

Needs from Hayden:
- Nothing now. The null keys in `weight_metrics.weight_classes` and the builder measurement params go to Tychus, then to the Review Build list.

Next step:
- Tychus sets per-class thresholds from `Saved/QA/anim_weight_table.md` (summary by label).
