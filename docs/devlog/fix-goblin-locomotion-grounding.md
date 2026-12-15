## 2026-12-14 — Claude — Goblin locomotion grounding, code side (WIP)   (branch: fix/goblin-locomotion-grounding, commits: WIP)

Status: Unverified (WIP, paused for an Orca restart; C++ not compiled yet)

Decisions in force:
- John, option A: goblins stay faster than a Lv1 player (Hayden's call). AI speeds and the AshenCombatTests speed
  assertions stay unchanged; no Rule-5 change. This branch lands together with Tychus's new clips
  (art/wave1-goblin-skitter-loco), not ahead of them.
- Tychus: light weight class; root_vs_stride_speed_ratio 0.80-1.35 on forward walk/run (WARN-only on back/side);
  offline foot_slide walk 6/9 cm, run reject 12 cm. No marked clip .uasset is committed until his clips land.

Changed so far:
- `Config/Animation/Goblin_Locomotion.json`: measured speed + foot-down times per clip (main clips), blend-space samples,
  max_play_rate 1.5, AI speed reference clips.
- `tools/ue5_apply_goblin_locomotion_markers.py`: idempotent Foot_L_Down/Foot_R_Down sync markers from the JSON (apply/verify).
- `AshenEnemyAnimInstance`: bounded play rate (LocoPlayRate in [1, 1.5], LocoBlendSpeed = GroundSpeed / rate).

Baseline (main clips, blend-space speeds from C++): forward ratio Walk_F 2.33, Run_F 2.82; back/side up to 4.72.
Walk_* foot_slide 32-42 cm FAIL (clip defect, Tychus's branch).

Not checked:
- Nothing compiled or run since the baseline; all changes above are Unverified.

Next step:
- AshenEnemyAnimBuilder: read samples from the JSON, wire LocoBlendSpeed/LocoPlayRate on the goblin BS player and
  write the ABP class defaults. Add tests: BS/ABP match the JSON; AI speeds <= forward clip speed x 1.5 (expected to
  fail until Tychus's clips are measured). Then build, rebuild goblin anim assets, run the after audit, the vt2 Goblin
  capture, run_checks -All, check_repo, CODEBASE_MAP.
