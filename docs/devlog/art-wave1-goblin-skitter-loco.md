## 2026-12-15 — Antigravity (Builder) — Wave 1 #3: Goblin Grounded Skitter Walk, Bounding Lope Run & Forward Idle   (branch: art/wave1-goblin-skitter-loco, commits: ae36d80..HEAD)

Status: Checked (visual sign-off pending Tychus gate and Hayden live PIE)

Changed:
- `tools/blender/lib/procedural_ik.py` + `tools/blender/lib/ue5_fbx_export.py` (Kael S2): extracted creature-agnostic procedural 2-bone IK (`solve_two_bone_ik`), basis-from-axes (`basis_from_y_and_z_hint`), grounded foot/ball posing (`pose_foot_and_ball`, `build_biped_foot_trajectory`), weapon-socket aiming (`load_socket_rot_blender`, `orient_weapon_hand`), shortest-arc quaternion keying (`enforce_quat_continuity_and_key`), and armature-only 60 FPS FBX action export (`export_armature_action_fbx`) for direct reuse by the Wave 2 Highland Troll rework.
- `tools/blender/author_goblin_skitter_loco.py`: refactored to consume `tools/blender/lib/procedural_ik.py` and `tools/blender/lib/ue5_fbx_export.py` (`$0` spend, zero machine-specific paths); keeps only Goblin-specific Option A gait tables and hunch/weapon choreography.
- `tools/lib/ue5_anim_import.py` + `tools/ue5_import_1p_anims.py` + `tools/ue5_import_goblin_skitter_loco.py` (Kael S1): extracted shared `import_fbx_anim_sequence` used cleanly by both `ue5_import_1p_anims.py` and `ue5_import_goblin_skitter_loco.py`; removed duplicated `_import_anim_fbx`, `_bake_combat_hand_grip`, and `_sample_all` from `ue5_import_goblin_skitter_loco.py` (now imports `_bake_combat_hand_grip` from `tools/ue5_retarget_goblin_anims.py` and reuses `tools/ue5_sample_anim_clips.py` helpers; official gate runs via `tools/visual_harness.py --anim-slop --run-ue`).
- `Content/Art/Animations/Goblin/A_Goblin_{Idle,Walk_*,Run_*}.uasset` (17 clips, FROZEN at `4813b1c`): replaced in-place at unchanged `/Game/Art/Animations/Goblin/` paths; untouched during S1/S2 refactor. C++ builders, `BS_Goblin_CombatLocomotion`, maps, master materials, and `Config/QA/anim_slop_thresholds.json` untouched.

### Measured Clip Speeds & Sync-Marker Contact Frames (for Kael BlendSpace / Sync Markers)

All 17 clips verified at 60 FPS (`0 FAIL`, `0 WARN` in `tools/anim_slop_metrics.py` on both `foot_l/r` and `ball_l/r`; `loop_seam = 0.00 cm / 0.0 deg`; `hand_r < pelvis_z = 0.0%`; `|chestYaw| <= 4.3 deg`; `foot_contact` within `-0.01..0.00 cm`).

| Clip | Dur (s) | Intervals (60 FPS) | Foot-Carried Speed (foot / ball cm/s) | Foot_L_Down (frame / stance span) | Foot_R_Down (frame / stance span) | Max \|ChestYaw\| | HandR_Z min/mean (cm) |
|---|---:|---:|---:|---|---|---:|---|
| `A_Goblin_Idle` | 2.000 | 120 | 0.0 / 0.0 | planted 0..120 (0.000..1.000) | planted 0..120 (0.000..1.000) | 1.1 deg | 79.7 / 82.0 |
| `A_Goblin_Walk_F` | 0.467 | 28 | **315.3 / 315.6** | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 2.5 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_FL` | 0.467 | 28 | 294.9 / 294.7 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.2 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_FR` | 0.467 | 28 | 292.5 / 294.0 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.2 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_L` | 0.467 | 28 | 263.0 / 260.8 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.7 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_R` | 0.467 | 28 | 259.6 / 258.4 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.7 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_B` | 0.467 | 28 | 273.1 / 263.4 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 2.7 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_BL` | 0.467 | 28 | 262.0 / 254.6 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.6 deg | 77.3 / 81.0 |
| `A_Goblin_Walk_BR` | 0.467 | 28 | 260.7 / 252.9 | **f0** (0..12, phase 0.000..0.429) | **f14** (14..26, phase 0.500..0.929) | 3.6 deg | 77.3 / 81.0 |
| `A_Goblin_Run_F` | 0.433 | 26 | **476.3 / 481.4** | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 3.6 deg | 71.9 / 77.0 |
| `A_Goblin_Run_FL` | 0.433 | 26 | 445.2 / 450.7 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 3.8 deg | 71.9 / 77.0 |
| `A_Goblin_Run_FR` | 0.433 | 26 | 441.1 / 449.9 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 3.8 deg | 71.9 / 77.0 |
| `A_Goblin_Run_L` | 0.433 | 26 | 377.2 / 379.7 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 4.3 deg | 71.9 / 77.0 |
| `A_Goblin_Run_R` | 0.433 | 26 | 371.4 / 376.8 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 4.3 deg | 71.9 / 77.0 |
| `A_Goblin_Run_B` | 0.433 | 26 | 387.6 / 382.0 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 3.5 deg | 71.9 / 77.0 |
| `A_Goblin_Run_BL` | 0.433 | 26 | 371.6 / 367.6 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 4.3 deg | 71.9 / 77.0 |
| `A_Goblin_Run_BR` | 0.433 | 26 | 369.4 / 365.4 | **f0** (0..7, phase 0.000..0.269) | **f13** (13..20, phase 0.500..0.769) | 4.3 deg | 71.9 / 77.0 |

Checked (command -> result):
- `tools/anim_slop_metrics.py` over all 17 sampled UE 5.9 clips (`foot_l/r` and `ball_l/r`) -> `OVERALL: PASS` (17/17 PASS, 0 FAIL, 0 WARN; `Idle` foot_slide `0.008 cm`, `Walk_*` `1.05..2.74 cm`, `Run_*` `0.87..2.41 cm`).
- Offscreen UE 5.9 QA strip (`-RenderOffscreen`) -> `goblin_skitter_loco_qa_sheet.png` (3272x2702, 6x8 labeled Front 3/4 + Side Profile on Z=0 ground grid with Cleaver attached) inspected via image read.
- `python -m py_compile tools/lib/ue5_anim_import.py tools/ue5_import_1p_anims.py tools/ue5_import_goblin_skitter_loco.py tools/blender/lib/ue5_fbx_export.py tools/blender/lib/procedural_ik.py tools/blender/author_goblin_skitter_loco.py` -> exit `0` (+ AST symbol contract check `SYMBOL_CONTRACT_OK` across all 20 imported symbols).
- `python tools/check_repo.py` -> `[CHECK_REPO] OK - 0 problems`.
- `python tools/check_lfs_diff.py --base origin/main --head HEAD` -> `[CHECK_LFS_DIFF] OK - 17 valid pointer(s), 0 problems` (identical 17 frozen `.uasset` pointers from `4813b1c`; zero re-saved binaries).
- `.\tools\run_checks.ps1 -Logic -SkipBuild` (run on `4813b1c`; no `.uasset` or C++ changed in S1/S2 refactor) -> `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- Offscreen `AshenPIE` (`-RenderOffscreen -ResX=960 -ResY=540`, graded by `tools/CheckVerify.ps1`, run on `4813b1c`) -> `[TESTS][RENDER] PIE telemetry OK (FPS=90.4, Moved=120.7cm, Mutable=True)` & `PASS (7/7 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.

Not checked:
- Live UE/Blender re-execution of the refactored S1/S2 Python scripts (pure Python + git only per task constraint while all 17 `.uasset`s remain frozen and item 38 holds the single UE slot).
- Live PIE visual feel with Kael's BlendSpace axis/sync-marker/play-rate wiring (owned by Kael's code branch) and Hayden live PIE sign-off.
- Windowed `run_checks.ps1 -Render` (intentionally run offscreen per PC-courtesy rule while Hayden uses the PC).

Known problems / still broken:
- `BS_Goblin_CombatLocomotion` still carries pre-Wave-1 axis speeds (`280 / 690`) and no sync markers until Kael merges his Wave 1 #3 code branch on top of these clips.

Needs from Hayden:
- Live PIE visual sign-off after Tychus gate + Kael BlendSpace integration.

Next step:
- Tychus reviews `goblin_skitter_loco_qa_sheet.png` and `art/wave1-goblin-skitter-loco`; Kael wires `Foot_L_Down`/`Foot_R_Down` markers and Option A BlendSpace axes from the table above.
