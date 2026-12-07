# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — Split-Rig 1P camera arms, runtime IK removal & phase-locked clip sweep   (branch: a16/split-rig, commits: 37b0590..HEAD)

Status: Checked (build + 26/26 logic + 5/5 real DX12 PIE render + 5s PIE MP4 + SwingPath export + repo checks passed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `Source/AshenCombat/{Public,Private}/AshenAnimInstance.{h,cpp}`: deleted runtime 1P arm Two-Bone IK and spine-pitch hacks (`FAshen1PViewLayerState`, `ApplyFirstPersonViewLayer`, `SetFirstPersonViewLayer`, `TwoBoneIK.h`); added `SetPrimaryActionTimeLocked()` / `UnlockPrimaryActionTime()` so 1P combo playback locks to `CombatComponent`'s authoritative `(Phase, PhaseAlpha)` clock under variable FPS, Chill, Battle Surge, and heavy-apex hold.
- `Source/AshenCombat/{Public,Private}/AshenCharacter.{h,cpp}`: wired Split-Rig (`Arms1PRigPivot` + owner-only `FirstPersonArmsMesh` + `FirstPersonWeaponMeshComp` + `FireballGatherMesh` with UE 5.9 `EFirstPersonPrimitiveType::FirstPerson`, `FirstPersonFieldOfView=84°`, `FirstPersonScale=0.45`), routed 1P weapon clips to `FirstPersonArmsMesh` and 3P/Kick clips to `GetMesh()`, hid 3P `head` + `upperarm_l/r` and set `FullBodyHeadMeshComp->SetOwnerNoSee(true)` (keeping `bCastHiddenShadow=true`) in local 1P (unhiding for co-op/external views), and added `FirstPersonArmsMesh->AddTickPrerequisiteActor(this)`.
- `Source/AshenCombat/Private/AshenEquipmentComponent.cpp`: addressed `a16/mutable-arms1p` deferred S5 (`MakeUniqueObjectName` on `MutableArms1PComp` + re-attach/re-sync fallback slots when `LeaderMesh` changes).
- `tools/ue5_export_1p_swing_path.py`, `Source/AshenCombat/Private/WeaponDataAsset.cpp`: added reusable UE Python exporter sampling `weapon_r_socket` into camera-space `FAshen1PSwingPath` keys and exported `A_John_1P_LightSlash_L1` into `L1.SwingPath` (linear ease `1.0f`).
- Flagged Rule-5 test commit: updated `AshenCombatTests.cpp` (`JohnAshenSpireDualMeshAndPerspective` Split-Rig + `FullBodyHeadMeshComp->bOwnerNoSee` + S5 re-registration in `Step3MutableEquipmentScabbardAndClearance`) and `AshenWorldTests.cpp` (Split-Rig `Arms1P` measurements, retired runtime-IK `Mp4L1PathMaxErrCm` check while keeping `<= 6.0°` live `weapon_r_socket` vs T2 sweep ray gate, S5 PIE check, `MutableArms1PVerification` `ViewTarget` restore, and `VisualHarnessTier1` combat/anim reset).
- `docs/DECISIONS.md`, `docs/ROADMAP.md`, `docs/DEVLOG.md`: recorded Split-Rig completion, retired `hand_r <= 5.0 cm` IK gate, and Hayden's $25 Fab budget.

Checked (command → result):
- `UnrealEditor-Cmd ... -Run=PythonScript -NullRHI -Script=.../tools/ue5_export_1p_swing_path.py` → exit 0 (`0 error(s)`, 9 monotonic `L1.SwingPath` keys exported from `A_John_1P_LightSlash_L1`).
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `26/26 PASS` (0 warnings/errors), Render `5/5 PASS` (`FPS=90.2, Moved=118.7cm, Mutable=True`; `A15_PIE_CAPTURE`: `15/15` shots + `100/100` MP4 frames, `l1_live_sweep_align_max_deg=1.65 <= 6.0`; `VISUAL_HARNESS_TIER1`: `4/4` shots, `arm_vs_cam_pitch_deg=12.77/12.76/12.77` at `0°/-60°/-80°`, `clearance=19.40/20.35/23.24 cm`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK` (`31 listed tests`, `0 problems`, `9/9` planted violations caught).
- Visual inspection of `Saved/QA/VisualHarness/01..04*.png` & `Saved/QA/A15PIE/{01,04,05,06,09}*.png` + encoded `Saved/QA/A15PIE/a16_split_rig_pie.mp4`: bare MetaHuman collarbone cape gone on -60°/-80° look-down, wall-adjacent blade clear of stone via `FirstPersonScale=0.45`, external 3/4 view intact.

Not checked:
- Live interactive PIE playtest & feel (sway/bob/sprint tuck, pitch-up/down swings, LMB-hold Heavy apex hold, TSR ghosting/motion blur under `FirstPersonScale=0.45`, `NM_Client` co-op replication); `L2/L3/H1-H3` `SwingPath` exports (waiting on chosen Fab/GEM-X 1P sword clips). Noticed, not touched: slight hollow inner-collar sliver at very bottom edge of `-80°` extreme look-down (`03_1P_LookDown80_Drawn.png`).

Known problems / still broken:
- Underlying `A_John_1P_LightSlash_L1` & `A_John_1P_Kick` clips are still our pre-Fab Blender placeholders; `L2/L3/H1-H3` still use 3P clips on `Arms1P` until Fab/GEM-X 1P clips are retargeted; owner 1P arms do not cast a 1P-posed shadow (deferred out of Milestone A).

Needs from Hayden:
- Live PIE visual sign-off on `a16/split-rig` + Rule-5 sign-off on the flagged test commit + final Fab pack picks from the $25 budget.

Next step:
- Retarget Hayden's chosen Fab (or GEM-X) 1P sword clips onto `Arms1P` and export each node's `SwingPath` via `tools/ue5_export_1p_swing_path.py`.

---

## 2026-12-07 — Gemini — Split-Rig Mutable `Arms1P` component (`CO_Ashen_Hero_Base` + Equipment)   (branch: a16/mutable-arms1p, commits: cb8a274..37b0590)

Status: Checked (Blender clip-hull audit + UE 5.9 Mutable two-component rebuild + build + 26/26 logic + 5/5 real DX12 PIE render + repo checks passed; Claude cold review addressed; no gameplay/camera visual changes yet — awaiting `a16/split-rig` wiring)

Changed:
- `docs/DECISIONS.md`, `docs/ROADMAP.md`, `docs/ASSET_SOURCES.md`: recorded Hayden's 2026-12-07 commitment to Split-Rig (`Arms1P` + arm/head-hidden 3P look-down body + 3P Kick), GEM-X 1P-staged video motion source (no paid packs), kept active `hand_r <= 5.0 cm` gate note until `a16/split-rig` deletes runtime IK, and logged `SM_ClipHull_1PBodyMask.fbx`.
- `tools/blender/build_mutable_clip_hulls.py`, `tools/ue5_sync_gear_catalog.py`: added watertight 28-tri stepped-prism `SM_ClipHull_1PBodyMask` (`x_upper=±31.2 cm`, `x_lower=±31.5 cm`, `y=±34 cm`, `z=[-15,215] cm`) with fail-closed BVHTree audit (`>= 99.5%` gate; raises on missing `upperarm_l/r`, missing `Gambeson`/`Gloves` FBX, or unmatched `--only`), and `--mutable-only` rebuild mode.
- `Source/AshenEditor/Private/AshenMutableBuilder.cpp`, `Content/Art/Gear/Mutable/{CO_Ashen_Hero_Base,ClipHulls/SM_ClipHull_1PBodyMask}.uasset`: added second UE 5.9 Mutable component `"Arms1P"` merging `BaseBody + Chest + Hands + Shoulders` with isolated `_A1P` + `Arms1P_Mask` tags, root always-active `SM_ClipHull_1PBodyMask` modifier, and `_A1P` copies of gear-vs-skin/sleeve clip modifiers.
- `Source/AshenCombat/{Public,Private}/AshenEquipmentComponent.{h,cpp}`: added `RegisterFirstPersonArmsMesh()` + `TeardownArms1PBindings()` + optional 3rd param on `InitializeForBodyMesh()` binding a second `UCustomizableSkeletalComponent("Arms1P")` to the shared `MutableInstance`, isolated `EnsurePostProcessAnimBP` body-drop flag + single `OnEquipmentChanged` broadcast per tick, and deduplicated `-NullRHI` fallback slots inheriting `OnlyOwnerSee`/`FirstPersonPrimitiveType`.
- Flagged Rule-5 test commits (`79a9490`, `37b0590`): added NullRHI `Arms1P` fallback + unregister assertions in `AshenCombatTests.cpp` (`Step3MutableEquipmentScabbardAndClearance`) and real DX12 PIE `AshenPIE.MutableArms1PVerification` (`AshenWorldTests.cpp` + `tools/expected_render_tests.txt`).

Checked (command → result):
- `blender --background --python-exit-code 1 --python tools/blender/build_mutable_clip_hulls.py -- --only SM_ClipHull_1PBodyMask` → `tris=28 non_manifold_edges=0`; `BaseBody` `11721/11721 (100.0%)` clipped / `12118/12118 (100.0%)` kept; `Gambeson` `4531/4531 (100.0%)` / `936/936 (100.0%)`; `Gloves` torso `N/A (0/0)`, `10636/10636 (100.0%)` kept; `--only NoSuchHull` fails closed (`RuntimeError`).
- `UnrealEditor-Cmd ... -ExecutePythonScript=.../tools/ue5_sync_gear_catalog.py --mutable-only` → `MUTABLE_BUILD_RESULT: state=2 compiled=1 saved=1`, `GEAR_CATALOG_SYNC_SUMMARY={"dt_ok": true, "mut_ok": true, "co_compiled": true}`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `26/26 PASS`, Render `5/5 PASS` (`MUTABLE_ARMS1P_AUDIT`: `Body_4` 40062 verts / 8 mats; `Arms1P_4` armored 19081 verts / 3 mats `min_abs_x=25.5` `leaks=0/0/0 pp_abp=1`; `Arms1P_5` bare 14650 verts / 1 mat `min_abs_x=28.2` `leaks=0/0/0`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK` (`31 listed tests`, `0 problems`, `9/9` planted violations caught).

Not checked:
- Live gameplay 1P camera attachment, `FirstPersonPrimitiveType` TSR/motion-blur behavior, and hiding `upperarm_l/r` on `GetMesh()` (deferred by design to `a16/split-rig`); `Shoulders` group on `Arms1P` (no shoulder armor row in `GearCatalog.json` yet); runtime cost of generating `Arms1P` on AI/remote instances; bright PBR close-up lighting on `Saved/QA/MutableArms1P/arms1p_{armored,bare}.png` (silhouette-dark under `L_DungeonGym` exposure; vertex buffer audit checked geometry).

Known problems / still broken:
- `a16/mutable-arms1p` does not attach `Arms1P` to `AAshenCharacter` yet (zero gameplay change until `a16/split-rig`); `Arms1P` studio audit PNGs are under-exposed silhouettes.

Needs from Hayden:
- Rule-5 sign-off on flagged test commits + approve new gate thresholds (`|X|<25.0 cm` armored / `min_abs_x>=27.5 cm` bare / `Z<75` / `Z>165` / `|X|>55` / Blender `99.5%`) + Q1 shoulder-gap call (whether ~7.5 cm upper-deltoid cut needs to move medially when 3P `upperarm_l/r` is hidden on `a16/split-rig`); when home, 2-minute broomstick `L1`+`Kick` video in `ArtSource/Motion/hayden_gemx/`.

Next step:
- Start `a16/split-rig` (camera-attached `Arms1P`, `FirstPersonPrimitiveType`, hide 3P `upperarm_l/r`+`head`, delete runtime arm IK).

---

## 2026-12-07 — Gemini — A1.5 T1/T2 1P SwingPath (L1) + Active-aligned flat-sole Kick & 7.5° dip   (branch: a15/1p-motion-pass, commits: a8e0d94..HEAD)

Status: Checked (Blender FK Kick + UE 5.9 import + build + 26/26 logic + 4/4 real DX12 PIE render + 5s PIE MP4 + repo checks passed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `WeaponDataAsset.{h,cpp}`, `AshenAnimInstance.{h,cpp}`, `AshenCharacter.{h,cpp}`: implemented T1 `FAshen1PSwingPath` (centripetal Catmull-Rom + shortest-arc Slerp on continuous `[0..3]` timeline) on `L1`, driving local-viewer right-arm IK directly (`bDirectWeights`, path-only `0.96` reach clamp, `LeftPosWeight=0` so underlying `A_John_1P_LightSlash_L1` keeps torso coil + off-hand brace/clear) with `0.10 s` smooth interrupt fade-out; added `AddTickPrerequisiteComponent(CombatComponent)` so visible 1P sword and Active sweep evaluate on the exact same tick (fixed `86.72° → 4.39°` live lag); moved hardcoded `0.30f` heavy hold to `FAshenComboNode::HeavyApexHoldSeconds`; added local-viewer-only `-7.5°` Kick camera pitch dip in `CalcCamera` (`SmoothedKickCameraPitchDipDeg`).
- `AshenCombatComponent.{h,cpp}`: implemented T2 server-safe unified sweep (`ComputeActiveSweepSegmentWorld`) sampling `ActiveNode->SwingPath` from deterministic `FirstPersonCameraBaseWorldLocation` (per-weapon extended `ReachCm` kept, `165 cm` on arming sword `L1`, Hayden 2026-12-07).
- `tools/blender/author_1p_winner.py`, `render_1p_anim_review.py`, `A_John_1P_Kick.uasset`: kept `GuardIdle` byte-identical; aligned FK Kick push to Active `f06→f09` (`foot_f09_z=1.317 m`, `push_bend=12.0°`, `hold_drift=0.0025 m`) and countered upward shin tilt (`foot_dorsi_deg=-16°`; flat-sole appearance is visual-only for Hayden in PIE).
- Flagged Rule-5 commits (`742f871`, `be199a9`, `4110da3`, + Hayden-approved PIE gate commit): registered `AshenPIE.A15CombatMotionCapture` & `AshenCombat.Combat.SwingPathAndUnifiedSweep`; added `PlayerCameraManager` `-7.5°` 1P dip / `0°` external-target asserts + Hayden-approved live PIE `hand_r` tracking (`<= 5.0 cm`) and live rendered `weapon_r_socket` blade-tip vs T2 sweep ray alignment (`<= 6.0°`) checks.

Checked (command → result):
- `author_1p_winner.py` + `ue5_import_1p_anims.py` → exit 0 (`errors: []`, `worst_finger_3d_rot_err_deg: 0.0` on all 3 clips; Kick `foot_f09_z=1.317 m`, `ball_dipped_ndc_y=-0.463`).
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `26/26 PASS` (incl. `SwingPathAndUnifiedSweep`), Render `4/4 PASS` (`FPS=87.9, Moved=121.5cm, Mutable=True`; `A15_PIE_CAPTURE`: `l1_active=12 kick_active=29 l1_path_samples=6 l1_path_max_err_cm=3.30 l1_live_sweep_align_max_deg=4.39`); `a15_1p_combat_pie.mp4` (`1,231,086 bytes`) & `a15_review_contact_sheet.png` visually inspected.
- `python tools/check_repo.py` & `test_check_repo.py` → `OK` (`30 listed tests`, `0 problems`, `9/9` planted violations caught).

Not checked:
- Live interactive PIE playtest & feel of T1/T2 L1 + flat-sole Kick (needs Hayden, incl. LMB-hold promotion / mid-Kick interrupt ease-out and ±30° pitch swings); `L2/L3/H1–H3/Push/Block` recipes (deferred until L1 + Kick lock); `NM_Client` co-op replication. Noticed, not touched: `CameraPunchPitch`/`CameraPunchRoll` unwired in `CalcCamera`; `tools/peer_claude.ps1` lacks `%APPDATA%\npm` PATH fallback; remote 3P observer blade won't match local 1P `SwingPath` arc (cosmetic).

Known problems / still broken:
- Kick still has no 3P clip for remote observers; `a15/review-followups` STR Kick tuning (`Base=200, PerSTR=36`, blocking `HeavyBrute` knockdown) still awaiting Hayden PIE call.

Needs from Hayden:
- Live PIE visual sign-off on `a15/1p-motion-pass` (T1/T2 `L1` slash feel & hitbox alignment + flat-sole `[Q]` Kick + `-7.5°` dip) + Rule-5 sign-off on flagged test commits.

Next step:
- Hayden live PIE pass on `a15/1p-motion-pass`, then scale `FAshen1PSwingPath` or proceed to Step #2 (`a0/lookdown-collar`, `a3/gore-hitbone`).
