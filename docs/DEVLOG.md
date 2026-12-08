# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — Voice-controlled GEM-X GPU webcam studio & 1P/3P evaluation   (branch: tools/gemx-webcam-studio, commits: 12a20cf..HEAD)

Status: Checked (CUDA YOLOX 36.1 FPS + voice listener + headless 3.5 s end-to-end GPU GEM-X & Blender retarget + file-backed Popen + stick math + Tk GUI smoke + `check_repo.py` passed; Hayden tested live and confirmed GEM-X webcam works for **3P** [Kick/enemies/3P body], not 1P sword swings)

Changed:
- `tools/motion/webcam_studio.py`, `tools/run_webcam_studio.ps1`, `tools/motion/voice_listener.ps1`: built interactive Tkinter webcam studio with offline Windows `System.Speech` voice control (`Action`/`Cut`/`Cancel`/`Keep`/`1P`/`3P`/`Split`/`Overlay`), warm CUDA GEM-X + `onnxruntime-gpu` (`tools/local_ai/.venv`), mid-solve/preview disk-deleting Trash/Cancel, frame trim/cut FBX exporter, and Move Tag + Notes metadata catalog (`kept/takes_index.json`).
- `tools/motion/stick_tracker.py`, `tools/blender/retarget_soma_to_john.py`: added colored-tip 2D HSV → 3D ray-sphere stick tracking, 70% hips + 30% shoulders heading calibration, and fast Blender Workbench 1P (`Arms1P`-clipped) + 3/4 side-by-side preview renderer + UE 5.9 slot-safe FBX export (`SK_Ashen_MetaHuman` + locked approved finger grips).
- `docs/DECISIONS.md`, `docs/DEVLOG.md`: recorded Hayden's 2026-12-07 call — single-camera GEM-X webcam mocap is for **3P** (Kick, enemies, Rival Knights), not 1P sword swings.

Checked (command → result):
- CUDA YOLOX 100-frame benchmark (`onnxruntime-gpu` + PyTorch `cudnn64_9.dll`) → `100 frames YOLOX CUDA: 2.77s (36.1 FPS)`.
- `.\tools\run_webcam_studio.ps1 -Video ...\selftest_3p5s.mp4` → exit 0 (`46.03s` total: `gemx_gpu=19.65s`, `npz_overlay=2.39s`, `blender_retarget_render=20.33s` on re-run); `PIPE_FIX_CHECK rc=0 elapsed=23.46s log_bytes=31912`.
- Synthetic 3D stick ray-sphere test → `[STICK_MATH_TEST] OK pixel_err=0.26px ang_err=0.139 deg conf=0.91`; `retarget_soma_to_john.py` stick pass → `stick_tracked_pct=100.0`.
- `python tools/motion/webcam_studio.py --smoke-gui --no-voice` → `[STUDIO_GUI_SMOKE] OK (3 frames displayed at 1163x654, bar_h=44, trim_h=42)`; `voice_listener.ps1` → `VOICE_READY:MS-1033-80-DESK`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK (80 python files, 0 problems)`, `9/9` planted violations caught.

Not checked:
- Importing any studio-exported `.fbx` into UE 5.9 PIE (`ue5_import_1p_anims.py` / `L_DungeonGym`) or running `run_checks.ps1` (no C++ or UE `.uasset` files changed).

Known problems / still broken:
- Single-camera GEM-X depth foreshortening and 1P eye-cone framing make raw webcam capture unsuitable for 1P sword swings (Hayden decision: use Fab 1P pack for `Arms1P`, keep studio for 3P Kick/enemies).

Needs from Hayden:
- Nothing for this branch (decide in next chat whether to merge `tools/gemx-webcam-studio` and which Fab 1P sword pack to retarget onto `a16/split-rig`).

Next step:
- In next chat: Hayden PIE sign-off on `a16/split-rig`, pick/retarget dedicated 1P sword pack onto `Arms1P`, and optionally import Hayden's GEM-X 3P Kick (`IMG_0710` `K04`) onto John's 3P legs.

---

## 2026-12-07 — Gemini — Split-Rig 1P camera arms, runtime IK removal & phase-locked clip sweep   (branch: a16/split-rig, commits: 87cbffa..HEAD)

Status: Checked (build + 26/26 logic + 5/5 real DX12 PIE render + 5s PIE MP4 + SwingPath export + repo checks passed; Claude cold review B1/S1/S3-S6/N1-N5 addressed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `Source/AshenCombat/{Public,Private}/AshenAnimInstance.{h,cpp}`: deleted runtime 1P arm Two-Bone IK and spine-pitch hacks (`FAshen1PViewLayerState`, `ApplyFirstPersonViewLayer`, `SetFirstPersonViewLayer`, `TwoBoneIK.h`); added `SetPrimaryActionTimeLocked()` / `UnlockPrimaryActionTime()` so 1P combo playback locks to `CombatComponent`'s authoritative `(Phase, PhaseAlpha)` clock under variable FPS, Chill, Battle Surge, and heavy-apex hold.
- `Source/AshenCombat/{Public,Private}/AshenCharacter.{h,cpp}`: wired Split-Rig (`Arms1PRigPivot` + owner-only `FirstPersonArmsMesh` + `FirstPersonWeaponMeshComp` + `FireballGatherMesh` with UE 5.9 `EFirstPersonPrimitiveType::FirstPerson`, `FirstPersonFieldOfView=84°`, `FirstPersonScale=0.45`); gated 3P `head`/`upperarm_l/r` bone hiding and `FullBodyHeadMeshComp->SetOwnerNoSee()` strictly on `IsLocalFirstPersonViewer()` so remote co-op teammates & external views keep full 3P head/arms (B1); bound Mutable `Arms1P` and `AlwaysTickPoseAndRefreshBones` only when locally owned via `PossessedBy`/`UnPossessed`/`OnRep_Controller` (S4); remapped Heavy Windup hold→Active start cleanly for zero 1-frame pop (S3); removed silent `FirstPersonWeaponMeshComp` skip (S5) and unused `GetActiveDisplayWeaponMeshComp` (N1).
- `Source/AshenCombat/Private/AshenEquipmentComponent.cpp`: addressed `a16/mutable-arms1p` deferred S5 (`MakeUniqueObjectName` on `MutableArms1PComp` + re-attach/re-sync fallback slots when `LeaderMesh` changes).
- `tools/ue5_export_1p_swing_path.py`, `Source/AshenCombat/Private/WeaponDataAsset.cpp`: added reusable UE Python exporter (fail-closed on missing `weapon_r_socket`/`lowerarm_r` or skeleton mismatch, S6) and exported `A_John_1P_LightSlash_L1` into `L1.SwingPath` (linear ease `1.0f`).
- Flagged Rule-5 test commits (`d2d5ad3` + review follow-up): updated `AshenCombatTests.cpp` (remote co-op unhidden + locally possessed 1P hidden + external ViewTarget unhidden + S3 Heavy Windup→Active continuity + S4 no remote Mutable `Arms1P` + S5 re-registration) and `AshenWorldTests.cpp` (removed silent `BodyM` fallbacks, renamed gate to socket-space blade tip, always-run `MutableArms1PVerification` `ViewTarget` cleanup, `VisualHarnessTier1` combat/anim reset).
- `docs/DECISIONS.md`, `docs/ROADMAP.md`, `docs/DEVLOG.md`: updated Split-Rig notes, retired `hand_r <= 5.0 cm` IK gate, aligned `DECISIONS.md:11` with Hayden's $25 Fab budget, and logged shadow gap.

Checked (command → result):
- `UnrealEditor-Cmd ... -Run=PythonScript -NullRHI -Script=.../tools/ue5_export_1p_swing_path.py` → `Python script executed successfully` (`0 error(s)`, 9 monotonic `L1.SwingPath` keys exported from `A_John_1P_LightSlash_L1` with bone/skeleton fail-closed checks).
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `26/26 PASS` (0 warnings/errors, incl. B1 remote/local/external + S3 Heavy Windup→Active continuity + S4 local-only `Arms1P`), Render `5/5 PASS` (`FPS=87.5, Moved=133.9cm, Mutable=True`; `A15_PIE_CAPTURE`: `15/15` shots + `100/100` MP4 frames, socket-space `l1_live_sweep_align_max_deg=0.27 <= 6.0` [0.27°–4.70° range across runs is sampling-phase noise across 4–5 discrete PIE frames between 0.25-spaced knots]; `VISUAL_HARNESS_TIER1`: `4/4` shots, `camera_clearance_signed_cm=20.81/21.09/22.85`, `inside_mesh_rays=0/0/0/0`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK` (`627 game-path refs, 33 catalog refs, 78 python files, 31 listed tests, 101 doc links, 0 problems`; `9/9` planted violations caught).
- Visual observations (`Saved/QA/VisualHarness/01..04*.png`, `Saved/QA/A15PIE/{01,04,05,06,09}*.png`, `Saved/QA/A15PIE/a16_split_rig_pie.mp4` — needs Hayden PIE sign-off): bare MetaHuman collarbone cape no longer appears on `-60°`/`-80°` look-down; wall-adjacent blade did not intersect stone in `01_1P_Level_Drawn.png`; external 3/4 view retains full head/arms/weapon.

Not checked:
- Live interactive PIE playtest & feel (sway/bob/sprint tuck, pitch-up/down swings, LMB-hold Heavy apex hold, TSR ghosting/motion blur under `FirstPersonScale=0.45`, `NM_Client` two-player PIE); screen-space projection offset between `84°` 1P FOV and `92°` world FOV (socket-space gate only); `Arms1PRigPivot` sway/bob offset under live mouse motion during Active; `L2/L3/H1-H3` `SwingPath` exports. Noticed, not touched: slight hollow inner-collar sliver at bottom edge of `-80°` look-down (`03_1P_LookDown80_Drawn.png`); `LiveDungeonGymSmoke` leaves an active slash running across sequential PIE tests (`VisualHarnessTier1` now resets combat/anim as a precondition).

Known problems / still broken:
- Local owner's world shadow is armless while `WeaponMeshComp->bCastHiddenShadow` casts the 3P-posed sword shadow (owner 1P arm-shadow proxy deferred out of Milestone A); underlying `A_John_1P_LightSlash_L1` & `A_John_1P_Kick` clips are pre-Fab Blender placeholders; `L2/L3/H1-H3` still use 3P clips on `Arms1P` until Fab/GEM-X 1P clips are retargeted; `ue5_export_1p_swing_path.py` `_phase_fraction` is linear and does not yet mirror Heavy `[HoldSec, ActiveEnd]` remapping (update before exporting Heavy H1–H3 nodes); `L1.SwingPath` durations/offsets are hand-copied between `WeaponDataAsset.cpp` and `ue5_export_1p_swing_path.py` (follow-up: load JSON or add drift test when scaling to full combo).

Needs from Hayden:
- Live PIE visual sign-off on `a16/split-rig` + Rule-5 sign-off on the flagged test commits + S2 decision (damp sway/bob to 0 during Active vs keep subtle sway) + confirm `DECISIONS.md:11` $25 Fab budget wording + final Fab pack picks.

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
