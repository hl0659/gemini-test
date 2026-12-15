## 2026-12-14 — Claude — Animation slop gate, phase A (offline clip metrics)   (branch: tools/anim-slop-gate, commits: 8e823d6..HEAD)

Status: Checked (measurement only; no animation asset changed; round-2 thresholds set by Tychus in `[RULE-5 REVIEW]` commit 5ec96ce)

Changed:
- `Config/QA/anim_slop_thresholds.json`: Tychus's thresholds; 8 graded in phase A, grip drift parked under `_phase_b_not_built` (Kael S1). Round 2 (Tychus): snap = spike vs local median or >= 65; screen-plane direction + per-node diagonal label overrides; edge window 0.55, reject 45 / 30x2; wind-up = release vector vs strike plane; ref-pose floor within ±1 cm. Also holds the phase B plug-in notes.
- `Config/QA/visual_harness_presets.json`: `anim_slop` sets `arming_sword_1p` (DA combo nodes) and `ash_hound` (a4 clips; fails closed on main).
- `tools/ue5_sample_anim_clips.py`: headless, read-only 60 FPS sampler. Reuses the camera rig and phase mirror from `ue5_export_1p_swing_path.py`.
- `tools/anim_slop_metrics.py` + `tools/test_anim_slop_metrics.py` (CI): pure-numpy metrics, with one planted defect per metric.
- `tools/visual_harness.py`: `--anim-slop[-only] --anim-sets`. Same runner and morning-report page. Exits 1 on FAIL, missing clip or NaN.

Checked (command → result):
- `python tools/test_anim_slop_metrics.py` → `[ANIM_SLOP_TESTS] OK - 70/70 checks passed`. Loosening any metric's threshold makes the tests fail.
- `python tools/visual_harness.py --anim-slop-only --run-ue --anim-sets arming_sword_1p,ash_hound` → `[ANIM_SLOP] FAIL - sets=2 clips=25 fail=13 warn=4 errors=0` (round 2; ref-pose floor: John −0.04 cm, hound 0.00 cm).
- `A_AshHound_Idle` FAIL: front toe raw Z −3.05 cm (−5.3 cm vs ref pose). `A_AshHound_Run_F` FAIL: front paws hover +6.5/+7.9 cm vs ref pose.
- `.\tools\run_checks.ps1 -Logic -SkipBuild` → `[TESTS] PASS (36/36 logic tests ...)`. `python tools/check_repo.py` → `0 problems`.

Not checked:
- Phase B PIE checks incl. grip drift (not built; 1P clips have no finger animation, so grip can't vary offline). Hound clips were sampled from a scratch copy of a4's blobs, deleted afterwards. a4 untouched.

Known problems / still broken:
- Snap still FAILs L3 (90.3), Push (89.7), H1 (41.2, local median 9.3), H2 (47.3, local median 13.4), hound JumpBite (23.6, local median 5.6).
- H1 edge_lead FAIL 50.9 (strip `anim_slop_edge_strip_arming_sword_1p_H1.png`); hound contact/slide/seam failures unchanged.

Needs from Hayden:
- Nothing now. Hayden sees Tychus's round-2 threshold list (5ec96ce) in the Review Build.

Next step:
- Kael/Tychus gate re-review; H1/H2 snap and H1 edge are for the animation lane, not this branch.
