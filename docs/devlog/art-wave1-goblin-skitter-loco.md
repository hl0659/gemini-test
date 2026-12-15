## 2026-12-15 — Antigravity (Builder) — Wave 1 #3 Stage 1: Feral Goblin Locomotion Rework (Pure Blender + tools/lib Cleanup)   (branch: art/wave1-goblin-skitter-loco)

Status: Checked (Stage 1 pure Blender authoring + 60 FPS preview MP4s complete; pending Tychus Art Gate before Stage 2 UE 5.9 import and Hayden live PIE sign-off)

Changed:
- `tools/lib/ue5_anim_pose.py`, `tools/lib/ue5_anim_sampling.py`: extracted public `bake_combat_hand_grip` and clip-sampling helpers (`round_finite`, `spawn_skeletal_mesh`, `skeleton_info`, `sample_plain_clip`, `write_sample_json`) from private cross-script imports; updated `tools/ue5_import_goblin_skitter_loco.py` (21-clip contract incl. 4 root-motion `TurnInPlace` clips), `tools/ue5_retarget_goblin_anims.py`, `tools/ue5_sample_anim_clips.py`, and `docs/CODEBASE_MAP.md`.
- `tools/blender/lib/procedural_ik.py`: added `load_socket_matrix_blender`, `set_root_world_yaw`, `ankle_from_ball`, `build_turn_foot_step`, and optional stance-velocity/liftoff tuning params on `build_biped_foot_trajectory`.
- `tools/blender/author_goblin_skitter_loco.py`: reworked all 21 Floor 1 Goblin locomotion clips (`A_Goblin_Idle` 144f angled `-30.0..-28.8 deg` & `36.1..41.1 deg` crouch; 8-dir Prowl `Walk_*` 34f with `Walk_F=227.1 cm/s`, `1.55/1.27 cm` slide, `37.1..38.6 deg` hunch, `-20.2..-4.0 deg` asymmetric twist; 8-dir Chase `Run_*` 28f with `Run_F=359.9 cm/s`, `1.85/1.47 cm` slide, `38.1..39.8 deg` hunch, `-20.6..-2.7 deg` twist; 4 root-motion `TurnInPlace_{L90,R90,L180,R180}` clips with `+-90/+-180 deg` root yaw and `0.10..0.65 cm` slide; cleaver surface clearance `>=10.9 cm` on Idle/Walk_F/Run_F/Turns). Built-in offline `anim_slop_metrics.py` grader fails closed. No `.uasset`s modified in Stage 1; `AM_Goblin_ShivStab` split to its own future branch per Kael contract.

Checked (command -> result):
- `blender --background --factory-startup -P tools/blender/author_goblin_skitter_loco.py` (hidden under `tools/window_watch.py`) -> `GOBLIN_SKITTER_AUTHOR_OK clips=21 fails=0` & `WINDOW_WATCH new_visible=0 other_visible=0`.
- Hidden Cycles OPTIX 60 FPS preview renders + `ffmpeg` encoding under `tools/window_watch.py` -> 4 MP4s (`01_idle_and_turns_60fps.mp4`, `02_prowl_vs_mira_60fps.mp4`, `03_chase_run_60fps.mp4`, `04_8dir_prowl_and_run_60fps.mp4`) + `05_metrics_summary.json`; all runs `WINDOW_WATCH new_visible=0 other_visible=0`; visually inspected via `read_file`.
- `python -m py_compile tools/lib/ue5_anim_*.py tools/ue5_import_goblin_skitter_loco.py tools/ue5_retarget_goblin_anims.py tools/ue5_sample_anim_clips.py tools/blender/lib/procedural_ik.py tools/blender/lib/ue5_fbx_export.py tools/blender/author_goblin_skitter_loco.py` -> exit `0`.
- `python tools/check_repo.py` -> `[CHECK_REPO] OK - 0 problems`.

Not checked:
- UE 5.9 import (`tools/ue5_import_goblin_skitter_loco.py`), `anim_slop` UE sampler, `run_checks.ps1`, and live PIE — intentionally excluded in Stage 1 (pure Blender only while RB4 packages).

Known problems / still broken:
- `A_Goblin_Run_FR` / `A_Goblin_Run_R` measure `2.28 / 2.17 cm` on `foot` (`1.53 / 1.44 cm` on `ball`, both `PASS` under `anim_slop` accept/reject; `Run_FR` cleaver clearance dips to `8.6 cm` on diagonal right-forward stride); `Content/Art/Animations/Goblin/*.uasset` still hold the earlier `4813b1c` clips until Stage 2 UE import after Tychus Art Gate.

Needs from Hayden:
- Nothing yet (Tychus Art Gate reviews Stage 1 60 FPS MP4s first; Hayden live PIE sign-off follows Stage 2 UE import + BlendSpace wiring).

Next step:
- Tychus reviews Stage 1 60 FPS MP4s + `05_metrics_summary.json`; once approved, run Stage 2 headless UE 5.9 import via `tools/ue5_import_goblin_skitter_loco.py` and hand off sync-marker contact frames & carried speeds to Kael.
