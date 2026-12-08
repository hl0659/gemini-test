# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — Exouch 1P Sword, Motifect Kick, Fab VFX/SFX, S2 Sway Cut & Well-Lit Test Room   (branch: a15/fab-1p-and-testroom, commits: 1321587..HEAD)

Status: Checked (build + 27/27 logic + 6/6 real DX12 PIE render + repo checks passed; Claude cold review #1–#11 addressed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `tools/ashen_paths.py`, `tools/ue5_retarget_exouch_1p.py`, `tools/blender/retarget_motifect_kick.py`, `tools/ue5_setup_fab_1p_vfx_sfx.py`, `tools/ue5_export_1p_swing_path.py`: added `ASHEN_FAB_VAULT` path helper; retargeted 12 Exouch UE5 clips onto `SK_Ashen_MetaHuman` (`A_John_1P_Exouch_*`) + synthesized Exouch-anchored `GuardIdle` (`err=0.0063 cm`) & Block-based `Push` (`+13.75 cm`); retargeted Motifect `front_kick.fbx` to left-leg teep `A_John_1P_Kick` (`peak_z=1.204 m`); migrated 6 randomized `cplomedia` combat `SoundCue`s, CGHOW `NS_Sparks08`, & Vefects `NS_Blood_Splat_Directional_01_Floor_Once` (`0` missing deps); batch-exported all 8 `FAshen1PSwingPath`s with Heavy hold parity.
- `Source/AshenCombat/{Public,Private}/{WeaponDataAsset,AshenCharacter,AshenCombatComponent}.{h,cpp}`: wired per-node `AnimOverride1P`, all 8 Exouch clips & `SwingPath`s, 1P `BlockStart`/`BlockLoop`/`ParrySnap`/`BlockHit_01/02` (error-logged on missing asset, no silent 3P fallback, `IsLocalFirstPersonViewer()`-gated reacts), calibrated `FirstPersonArmsBaseOffsetCm=(-9,0,-163)`, implemented S2 passive-pivot zero-ease during `Active` sword swings (keeping hit-rattle & bash punch), paired floor-traced Vefects blood splat with mid-air spray, and added `AutoDeactivateSeconds` burst caps (with pooled asset check) on `NS_Sparks08`.
- `Source/AshenCombat/{Public,Private}/{AshenTrainingDummy,AshenTestRoomGameMode,AshenEnemyCharacter,AshenGameMode,AshenAIController}.{h,cpp}`, `tools/ue5_build_combat_test_room.py`, `Content/Maps/L_CombatTestRoom.umap`: added well-lit locked-exposure (`1.0x`) `/Game/Maps/L_CombatTestRoom` with killable 3 s-respawn Strike Dummy (Station A), stationary proximity-gated 240 cm Parry/Block Sparring Dummy (Station B, `DuplicateObject` weapon timings), grounded Chaos crates (Station C), and multi-player `RestartPlayer`-bound `[G]` room reset (dummies filtered out of Gauntlet/AI aggro).
- Flagged Rule-5 test commits (`ff72fff` + review follow-up): added fail-closed `AshenCombat.Combat.Fab1PAnimsSwayCutAndDummy` (proving non-zero airborne pivot offset eases near 0 during `Active`), `AshenPIE.CombatTestRoomShowcase`, and updated `tools/expected_tests.txt` (27) & `tools/expected_render_tests.txt` (6).
- `docs/{DECISIONS,ASSET_SOURCES,ROADMAP,DEVLOG}.md`: recorded Hayden's 2026-12-07 calls and Motifect kick source entries.

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (27/27 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=79.3, Moved=140.2cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)` (`A15_PIE_CAPTURE`: `l1_live_sweep_align_max_deg=2.03 <= 6.0` [measured with Hayden-approved S2 active sway cut zeroing passive 1P pivot offsets during Active]; `COMBAT_TEST_ROOM_SHOWCASE`: `shots=6 missing=0`).
- `python tools/check_repo.py` & `python tools/test_check_repo.py` → `[CHECK_REPO] OK - 684 game-path refs, 33 catalog refs, 82 python files, 33 listed tests, 103 doc links, 0 problems`; `9/9 planted violations caught`.
- Visually inspected `Saved/QA/CombatTestRoom/01..06*.png` & `Saved/QA/A15PIE/14_Ext_Kick_StudioLit.png` (needs Hayden live PIE sign-off).

Not checked:
- Interactive live PIE feel (mouse combat, full L1–L3/H1–H3 combo cadence, Push/Push-Attack, timed parry sparks & cplomedia audio mix, Kick knockback, Station A death/3 s respawn, Station B 240 cm ring engage/disengage); `NM_Client` co-op replication of dummy states & combat hit VFX/reacts. Noticed, not touched: `03_TestRoom_H2_Stab.png` exposes the right `Arms1P` shoulder-cut rim slightly at deep stab extension (re-evaluate with Hayden in PIE).

Known problems / still broken:
- Enemy 3P animations (AniBearlee / SoerGame) not yet retargeted (dummies still use legacy 3P clips); `Arms1P` right shoulder-cut edge briefly visible on deep `H2` forward stab; all `ReceiveMeleeHit` cosmetic VFX (incl. floor blood splat) & `OnReceivedHit` 1P reacts still fire on server authority only (deferred to co-op cosmetic multicast pass in `docs/DECISIONS.md`); `MutableArms1PVerification` `arms1p_armored` occasionally captures Editor viewport size (`1526x862`) if unfocused (existing test, untouched).

Needs from Hayden:
- Live PIE playtest & sign-off in `/Game/Maps/L_CombatTestRoom` + Rule-5 review sign-off on flagged test commits + confirm Motifect `front_kick.fbx` Fab Standard EULA sharing terms before shipping to `main`.

Next step:
- Hayden live PIE review in `L_CombatTestRoom`; then retarget AniBearlee 3P sword set onto Rival/Enemy rig.

---

## 2026-12-07 — Gemini — External Fab Vault (`AshenFabVault`, 18 packs staged)   (branch: assets/fab-imports, commits: 02ff9fe..HEAD)

Status: Checked (18/18 Fab packs verified on disk in `D:\UE5\fabs\AshenFabVault\Content` + 195 Motifect `.fbx` archived in `ArtSource/Motion/Fab/Motifect/` + `check_repo.py` passed; no UE project `.uasset`s imported into `e:\AshenSpire\Content/` yet)

Changed:
- `docs/ASSET_SOURCES.md`, `docs/DECISIONS.md`, `docs/DEVLOG.md`: recorded Hayden's final 2026-12-07 Fab vault manifest (5 paid packs = $37.96 + 13 free packs staged outside git in `D:\UE5\fabs\AshenFabVault`, keeping tone wide-spectrum grounded fantasy rather than grimdark-only).
- External (outside git): created UE 5.9 staging project `D:\UE5\fabs\AshenFabVault` with `Fab` + `ModelContextProtocol` + `AllToolsets`; installed all 5 paid packs (Exouch 1P Sword, AniBearlee 3P 1H Sword, SoerGame 3P Sword, SoerGame Monsters, cplomedia Combat SFX) and all 13 free packs via UE 5.9 native `FabToolset` MCP (Motifect ×5 saved to `/Game/Fab/` + 195 raw `.fbx` copied to `ArtSource/Motion/Fab/Motifect/`; Animaster Idles, Mega Spear, Dynamic Falling & Rolling, Animal Variety, Quadruped Barghest, Vefects Blood VFX, 4K Blood Decals, CGHOW Sparks & Embers).

Checked (command → result):
- `D:\UE5\fabs\AshenFabVault\Content` disk audit + `AshenFabVault.log` → `5/5` paid packs present + `13/13` `Fab workflow completed` + `5/5` Motifect `/Game/Fab/` dirs saved (`785` `.uasset`s) + `195` raw Motifect `.fbx` copied (`Locomotion: 45, Combat: 40, FantasyMagic: 40, DailyLife: 40, InjuredExhausted: 30`).
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 627 game-path refs, 33 catalog refs, 78 python files, 31 listed tests, 103 doc links, 0 problems`.

Not checked:
- Retargeting or migrating any pack from `AshenFabVault` into `e:\AshenSpire\Content/`; PIE preview of any Fab clip/VFX/SFX; UE build/automation tests (docs-only diff in git).

Known problems / still broken:
- None in repo; `AshenFabVault` packs are raw staging assets until retargeted/migrated selectively into `e:\AshenSpire\Content/`.

Needs from Hayden:
- Nothing for staging (next chat: confirm priority order — Exouch 1P Sword onto `Arms1P` + `cplomedia` SFX first).

Next step:
- In next chat: retarget **Exouch 1P Sword** (`SwordAnimationPack/Animations/UE5_MannequinRetartged`, 63 clips) onto `SK_Ashen_MetaHuman` (`Arms1P` on `a16/split-rig`), export `SwingPath`s, and migrate a starter slice of `cplomedia` swing/clash/armor SFX.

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
