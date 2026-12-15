## 2026-12-14 — Claude — Full slop audit + weight metrics ("floaty" detection)   (branch: tools/anim-weight-metrics, commits: a7f174b..HEAD)

Status: Checked (measurement only; no animation asset changed). Round 1 (Kael) + round 1b (Tychus) applied; awaiting gate re-review.

Changed:
- `Config/QA/anim_slop_thresholds.json`: `[RULE-5 REVIEW]` a7f174b `weight_metrics` block; `[RULE-5 REVIEW]` 4435834 Tychus weight thresholds + `exempt_clips`; `[RULE-5 REVIEW]` e50b0f3 `planted_foot_slide.offline_in_place`.
- `Config/QA/visual_harness_presets.json`: additions only (102 lines): 6 audit sets listed by content folder (`clip_dirs`), `audit_sets`.
- `tools/anim_clip_sets.py` (folder resolver, kind/loop from names), `tools/anim_weight_metrics.py` (weight metrics, moved out of `anim_slop_metrics.py`), sampler weapon/player tracks, `--anim-audit`, tests + CI.
- Facing = peak over wind-up+active. Hang/vacc limits apply to attacks only, bob limits to walk/run only, stride ratio to forward walk/run only (back/side reported).

New thresholds for Hayden (light / medium / heavy; WARN-only, never FAIL):
- hang_float: pelvis_hang_ms_max 260/280/320; pelvis_vacc_peak_per_L_s2_min 8/9/10; root_vacc_peak null (PIE B); bob_amplitude_per_L 0.025-0.095 / 0.020-0.080 / 0.030-0.085; bobs_per_stride 1.5-2.3 / 1.5-2.3 / 1.6-2.3
- attack_planted: planted_feet_mean_min 0.60/0.70/1.15 (exempt: A_Goblin_LeapAttack, A_Goblin_BeastPounce); planted_slide_per_L_max 0.25/0.25/0.20
- stride_speed: root_vs_stride_speed_ratio 0.80-1.35 / 0.80-1.30 / 0.85-1.25
- anticipation_impact: windup_to_active 1.8-8 / 1.3-9 / 2.5-8; head_peak_speed_per_L_s_min 12/15/14 (exempt: A_John_1P_Exouch_Push, A_HighlandTroll_Thrust = stomp); head_time_to_peak_ms_max 100/100/110; impact_decel_per_L_s2_min 60/65/70; followthrough_ms 45-350 / 45-380 / 100-450; recovery_ms_min 200/200/450
- attack_facing (peak): root_facing_deg_max 55/50/45; chest_facing_deg_max 70/65/55
- impact_height_frac_min 0.45/0.55/0.55; impact_below_player_band_cm_max 55/35/25; windup_visible_frac_min 0.70/0.75/0.85; pelvis_toward_target_per_L_min 0.05/0.15/0.20; hand_dip_per_L_min medium 0.06
- Offline in-place foot slide: walk accept 6.0 / reject 9.0 cm, run reject 12.0 cm (PIE phase-B limits unchanged: walk 4/6, run 10).

Checked (command → result):
- `python tools/test_anim_weight_metrics.py` → `OK - 61/61`; `python tools/test_anim_slop_metrics.py` → `OK - 73/73`; `python tools/check_repo.py` → `0 problems`.
- `python tools/visual_harness.py --anim-audit` → `sets=7 clips=205 slop_fail=65 slop_warn=22 errors=0` (was 78/15 before the slide change; mocap 20→9, Enemy3P 17→15, goblin 16 and troll 20 unchanged; all goblin walks still FAIL slide at 32-42 cm).
- Ash Hound (clips scratch-exported from a4/ash-hound, deleted after): walks still FAIL slide at 12.3 / 13.1 / 15.6 cm; set 9 FAIL / 2 WARN of 18.
- Same 205 clips after the folder listing (set diff empty); weight results identical across the module split.

Not checked:
- Live PIE; ABP play-rate scaling. Stride ratio has no root speed for Enemy3P and most mocap forward clips (not in a blend space) → INFO.
- `run_checks.ps1` not rerun this round (last: 36/36, verdict FAIL on the HTTP probe warning only).

Known problems / still broken:
- Facing peak WARNs most attacks (unlabeled 18/19, mocap 7/9). Tychus to judge whether the limits or the clips are off.

Needs from Hayden:
- Sign-off on the three `[RULE-5 REVIEW]` commits and the thresholds above (via Review Build).

Next step:
- Tychus/Kael re-review round 1 + 1b.
