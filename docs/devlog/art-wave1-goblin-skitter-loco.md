## 2026-12-15 — Antigravity (Builder) — Wave 1 #3: Goblin Grounded Skitter Walk, Bounding Lope Run & Forward Idle   (branch: art/wave1-goblin-skitter-loco, commits: ae36d80..HEAD)

Status: Checked (visual sign-off pending Tychus gate and Hayden live PIE)

Changed:
- `tools/blender/author_goblin_skitter_loco.py`: deterministic 60 FPS Blender 5.2 biomechanical 2-bone IK authoring script on the canonical 54-bone UE 5.9 Goblin rig (`$0` spend, zero machine-specific paths) generating forward-facing hunched `A_Goblin_Idle`, 8-dir Option A skitter-trot `A_Goblin_Walk_*`, and 8-dir two-legged bounding predator `A_Goblin_Run_*` (NO all-fours).
- `tools/ue5_import_goblin_skitter_loco.py`: headless UE 5.9 FBX importer (`FBXALIT_SET_RANGE`, 60 FPS, `force_root_lock=True`), canonical 30-finger `A_Goblin_HandPose_Combat` grip baker, and 60 FPS clip sampler for `tools/anim_slop_metrics.py`.
- `Content/Art/Animations/Goblin/A_Goblin_{Idle,Walk_*,Run_*}.uasset` (17 clips): replaced in-place at unchanged `/Game/Art/Animations/Goblin/` paths; C++ builders, `BS_Goblin_CombatLocomotion`, maps, master materials, and `Config/QA/anim_slop_thresholds.json` untouched.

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
- `python tools/check_repo.py` -> `[CHECK_REPO] OK - 0 problems`.
- `python tools/check_lfs_diff.py --base origin/main --head HEAD` -> `[CHECK_LFS_DIFF] OK - 0 problems`.
- `.\tools\run_checks.ps1 -Logic -SkipBuild` -> `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- Offscreen `AshenPIE` (`-RenderOffscreen -ResX=960 -ResY=540`, graded by `tools/CheckVerify.ps1`) -> `[TESTS][RENDER] PIE telemetry OK (FPS=90.4, Moved=120.7cm, Mutable=True)` & `PASS (7/7 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.

Not checked:
- Live PIE visual feel with Kael's BlendSpace axis/sync-marker/play-rate wiring (owned by Kael's code branch) and Hayden live PIE sign-off.
- Windowed `run_checks.ps1 -Render` (intentionally run offscreen per PC-courtesy rule while Hayden uses the PC).

Known problems / still broken:
- `BS_Goblin_CombatLocomotion` still carries pre-Wave-1 axis speeds (`280 / 690`) and no sync markers until Kael merges his Wave 1 #3 code branch on top of these clips.

Needs from Hayden:
- Live PIE visual sign-off after Tychus gate + Kael BlendSpace integration.

Next step:
- Tychus reviews `goblin_skitter_loco_qa_sheet.png` and `art/wave1-goblin-skitter-loco`; Kael wires `Foot_L_Down`/`Foot_R_Down` markers and Option A BlendSpace axes from the table above.
