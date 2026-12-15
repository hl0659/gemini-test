## 2026-12-14 — Builder (Wave 1 #5) — Clear Player 1P animation slop-gate FAILs   (branch: art/wave1-1p-slop-fixes, commits: db4ad14..HEAD)

Status: Checked (visual sign-off pending Tychus gate and Hayden live PIE)

Changed:
- `tools/ue5_fix_1p_anim_slop.py` (added in `db4ad14`, removed in follow-up cleanup commit per Kael code gate / Rule 8 — one-off repair script with fixed key windows remains reproducible in git history at `db4ad14`; zero threshold or combo-timing changes).
- `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kruber_L3_Overhead.uasset` (`L3` + `john_1p_other`): removed Recovery Gram-Schmidt wrist flip on `hand_r` + `lowerarm_twist_01/02_r` (keys 13..18); `arming_sword_1p/L3` snap `90.28 -> 21.48 deg/f` (5 -> 0 failing steps), `john_1p_other` snap `73.87 -> 18.91 deg/f` (2 -> 0 failing steps).
- `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_Push.uasset` (`Push`): unwrapped `+/-115 deg` forearm twist flips on `lowerarm_twist_01/02_l` & `_r` and smoothed `hand_r`/`hand_l` windup & recovery arcs while preserving the flat-blade Sasuke shove (`keys 5..12`); snap `89.66 -> 29.36 deg/f` (14 -> 0 failing steps).
- `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L3_SweepRL.uasset` (`H1`): smoothed `hand_r`/`lowerarm_r`/`upperarm_r` spikes and rolled `hand_r` earlier around the `weapon_r_socket` blade axis (`+30 deg` apex / `+50 deg` entry, keys 2..16); `edge_lead` `50.94 -> 13.53 deg` (f22 `50.9 -> 7.1 deg`, PASS), `flat_facing` `0.567 -> 0.230` (PASS), `windup_plane` `WARN 34.25 -> PASS 33.46`, `rotation_snap` `41.18 -> 30.96 deg/f` (4 -> 0 failing steps).
- `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H3_HeavySweepLR.uasset` (`H2`): smoothed Recovery-entry kink on `lowerarm_r` (keys 21..28) + margin pass on `hand_r`/`upperarm_r`; `rotation_snap` `47.31 -> 32.55 deg/f` (1 -> 0 failing steps), `edge_lead` `15.18 -> 12.23 deg`.
- `Content/Data/Weapons/DA_Weapon_ArmingSword.uasset`: re-exported `FAshen1PSwingPath` via `tools/ue5_export_1p_swing_path.py` (timings, hitstop, and `CameraFeel` untouched).

Checked (command → result):
- `python tools/visual_harness.py --anim-slop-only --run-ue --anim-sets arming_sword_1p` → `[ANIM_SLOP] Checked - sets=1 clips=7 fail=0 warn=2 errors=0` (`L3`/`H1`/`H2`/`Push` all `PASS`; pre-existing `L2`/`PushAttack` `edge_lead` WARNs untouched).
- Headless 60 FPS sampler (`ue5_sample_anim_clips._sample_plain_clip` + `anim_slop_metrics.grade_clip`) on all 10 `john_1p_other` clips → `10/10 PASS, 0 FAIL` (`A_John_1P_Kruber_L3_Overhead` `73.872 -> 18.913 deg/f`).
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 868 game-path refs, 34 catalog refs, 108 python files, 43 listed tests, 114 doc links, 184 codebase-map refs, 0 problems`.
- `python tools/test_anim_slop_metrics.py` → `[ANIM_SLOP_TESTS] OK - 70/70 checks passed`.
- `python tools/check_lfs_diff.py --base main --head HEAD` & `--base origin/main --head HEAD` → `[CHECK_LFS_DIFF] OK - 0 problems`.
- `.\tools\run_checks.ps1 -Logic -SkipBuild` → `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- Real DX12 `AshenPIE` render suite (`-RenderOffscreen -ResX=960 -ResY=540 -NoTextureStreaming -NoSplash -Unattended -NoSound`, graded via `tools/CheckVerify.ps1` against `tools/expected_render_tests.txt`) → `Passed=7/7 Failed=0 NameProblems=0 LogErrors=0`, `TELE_PASSED=True FPS=97.1 Moved=106.9 Mutable=True`, `l1_live_sweep_align_max_deg=2.47` (`<= 6.0 deg`).
- Real 60 FPS PIE before/after QA contact sheet (`1p_slop_fixes_qa_sheet.png`) + H1 edge-lead strip (`h1_edge_lead_before_after_strip.png`) generated and visually inspected in `wave1_1p_qa/`.

Not checked:
- Windowed `.\tools\run_checks.ps1 -Render` (held per PC-courtesy rule prohibiting visible UE windows while Hayden uses the PC; identical 7-test `AshenPIE` suite ran offscreen via `-RenderOffscreen` and passed `7/7` with `CheckVerify.ps1`).
- Live human PIE feel check by Hayden (required for `Hayden-approved`).

Known problems / still broken:
- `L2` (`edge_lead` WARN `41.51 deg`) and `PushAttack` (`edge_lead` WARN `35.56 deg`) remain pre-existing WARNs (not FAILs; out of scope for this branch).
- `tools/blender/author_1p_avenue_a.py` `distribute_forearm_twist` still has the `+/-180 deg` twist-angle wrap (noticed, not touched).

Needs from Hayden:
- Tychus visual gate review of `1p_slop_fixes_qa_sheet.png` + `h1_edge_lead_before_after_strip.png`, then Hayden live PIE sign-off before merge to `main`.

Next step:
- Tychus & Kael gate review on `art/wave1-1p-slop-fixes`.
