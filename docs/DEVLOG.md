# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini — Blade Trail Bisect/Fix, Reusable Per-Node CameraFeel, Meaty SFX & Floor Blood Clusters   (branch: a16/combat-polish-and-trail-bisect, commits: 98ae978..HEAD)

Status: Checked (build + 28/28 logic + 6/6 real DX12 PIE render incl. frozen-frame blade trail pixel-delta gate + repo checks passed; visual & audio feel sign-off needs Hayden-approved in live PIE)

Changed:
- `Source/AshenCombat/Private/AshenBladeTrailComponent.cpp`, `tools/ue5_build_combat_foundations_assets.py`, `Content/Art/VFX/Materials/M_Ashen_BladeTrail.uasset`: ran Claude's 4-variant PIE bisect (`FirstPerson`/`None` × `M_Ashen_BladeTrail`/`BasicShapeMaterial`), proving `BasicShapeMaterial` rendered while pale ~10%-opacity `M_Ashen_BladeTrail` vanished against near-white walls and horizontal sweeps sat edge-on; rebuilt `M_Ashen_BladeTrail` as a high-contrast dual-band dark-charcoal wake + 3.0× gleaming silver edge and added a crossed perpendicular outer-edge strip inside the single fixed-capacity mesh section (`section_creates=1`).
- `Source/AshenCombat/{Public,Private}/{WeaponDataAsset,AshenCharacter}.{h,cpp}`, `Content/Data/Weapons/DA_Weapon_ArmingSword.uasset`, `tools/blender/author_1p_kruber_and_push.py`, `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_{Kruber_L3_Overhead,Exouch_Push}.uasset`: added reusable data-driven `FAshenComboCameraFeel` on `FAshenComboNode` (windup pitch/roll/FOV anticipation, active pitch/roll/FOV/lunge, hit-confirm kick) authored across all 7 Kruber nodes and wired local-viewer-only in `CalcCamera`; re-authored `L3` Overhead to chamber cleanly above the viewport (`tip_z_span=193.6 cm`, `-95.2..+98.3 cm`) and Sasuke `Push` from the exact posed blade plane (`min_signed_clear=4.05 cm`, zero blade/cuff clipping).
- `Source/AshenCombat/{Public,Private}/{AshenCombatAudioConfig,AshenAudioSubsystem,AshenCombatComponent,AshenEnemyCharacter,AshenDestructibleProp}.{h,cpp}`, `Content/Audio/{Combat/Fab/SC_Ashen_Fab_{HitFlesh,HitFleshHeavy,PropShatter},Mix/SConc_CombatImpact}.uasset`, `Content/Data/Audio/DA_CombatAudioConfig.uasset`: replaced attack-stat `HitArmor` routing with target `bHasMetalArmor`/`bHasMetalHelm` checks so fleshy/gambeson targets play dual-layered meaty `HitFlesh` / `HitFleshHeavy` (`SoundNodeMixer` cut + low body thump); added `90 ms` `PropShatter` cooldown + `SConc_CombatImpact` `MaxCount=2` + softened woody `PropShatter` (`0.48..0.58`) preventing Fireball multi-crate ear blowouts.
- `Source/AshenCombat/{Public,Private}/AshenCombatVFXSubsystem.{h,cpp}`: restricted vertical-drip `MI_Blood_Trail` strictly to vertical walls oriented along `-WorldUp`; floors now spawn damage-scaled (`0.80×..2.20×`) 2–3 decal multi-splat clusters (`MI_Blood_Splatter` + `MI_Blood_PoolFootprints`, random 360° yaw, 60 s lifetime, 48-decal ring buffer).
- Flagged Rule-5 test commit: updated `AshenCombatTests.cpp` (16 events incl. `HitFleshHeavy`, `PropShatter` cooldown, 60 s / 48-cap / damage-scaled cluster blood decal checks) and `AshenWorldTests.cpp` + `AshenWorld.Build.cs` (`ImageWrapper` frozen-frame shown-vs-hidden `BLADE_TRAIL_1P_PIXEL_DELTA` gate in `CombatTestRoomShowcase`).

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (28/28 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=68.2, Moved=196.3cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)` (`A15_PIE_CAPTURE`: `l1_live_sweep_align_max_deg=1.81`; `BLADE_TRAIL_1P_GEOM`: `samples=9 tip_span_cm=180.9 section_creates=1`; `BLADE_TRAIL_1P_PIXEL_DELTA`: `frozen_roi_px_gt10=3610 max_diff=89.7`; `COMBAT_TEST_ROOM_SHOWCASE`: `shots=8 missing=0`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 708 game-path refs, 33 catalog refs, 84 python files, 34 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.
- Visually inspected `Saved/QA/CombatTestRoom/{03,04,06,08}*.png` (visible silver/charcoal blade trail on `04` L3 & `03` H1, zero blade/palm clipping on `06` Sasuke Push, organic multi-splat floor clusters with zero drips on `08`).

Not checked:
- Live interactive PIE feel of all 7 `CameraFeel` profiles, dual-layered `HitFlesh`/`HitFleshHeavy` audio mix, Fireball multi-crate explosion loudness, and Claude cold review on `a16/combat-polish-and-trail-bisect`.

Known problems / still broken:
- Enemy 3P animations (AniBearlee / SoerGame) not yet retargeted; cosmetic hit VFX/audio remain server-authority-only until co-op multicast pass; `AshenPIE.A0GripAndReadability` flaked once on missing screenshots before passing cleanly on re-run (pre-existing).

Needs from Hayden:
- Live PIE playtest & sign-off in `/Game/Maps/L_CombatTestRoom` + Rule-5 sign-off on the flagged test commit + confirm whether to run a Claude cold-review pass before merging.

Next step:
- Hayden live PIE playtest of `a16/combat-polish-and-trail-bisect` in `L_CombatTestRoom`.

---

## 2026-12-08 — Gemini — Real Combat Foundations (Audio/VFX/DA/Decals) & Kruber 1H Sword 1P Set   (branch: a16/combat-foundations-and-kruber-1p, commits: 589f999..HEAD)

Status: Checked (build + 28/28 logic + 6/6 real DX12 PIE render + repo checks passed; Claude cold review B1/B2/S1–S8/N1/N3/N4 fixed, N2 deferred; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `Source/AshenCombat/{Public,Private}/{AshenCombatAudioConfig,AshenAudioSubsystem,AshenCombatVFXSubsystem,AshenBladeTrailComponent}.{h,cpp}`, `AshenCombat.Build.cs`, `AshenSpire.uproject`, `Config/DefaultGame.ini`: built real UE5 `UWorldSubsystem`s for Audio (SoundMix/SoundClass/Attenuation `NonSpatializedRadiusStart=150cm`/`End=80cm` fail-closed verified, `SConc_CombatSwing` `bLimitToOwner=true`, `EPhysicalSurface` routing, preloaded `DA_CombatAudioConfig`) and VFX (preloaded Niagara, outward away-from-attacker blood spray vs `-SwingDirection` spark bounce, local-viewer near-plane push, bounded 24-slot 22 s fading `BloodDecals` ring buffer); added fixed-capacity `UAshenBladeTrailComponent` (`section_creates=1`); declared `ProceduralMeshComponent` in `.uproject`; registered `Weapon` & `CombatAudioConfig` in `AssetManagerSettings` (`CookRule=AlwaysCook`).
- `Source/AshenCombat/{Public,Private}/{WeaponDataAsset,AshenCombatComponent,AshenCharacter,AshenEnemyCharacter,AshenDestructibleProp,AshenHUD}.{h,cpp}`, `Content/Data/Weapons/DA_Weapon_ArmingSword.uasset`: isolated enemy `EquippedWeapon` via `DuplicateObject` (`BladeLengthCm=92`), migrated combo graph to `FName` NodeIds with fail-loud validation of entry/edge/duplicate IDs (7-node VT2 Kruber 1H Sword incl. `H2->L3` elite mixup), moved all Arming Sword data to on-disk `DA_Weapon_ArmingSword` (deleted ~450-line hardcoded C++ constructor & legacy `VFX_BloodSplat`/`HitSoundAsset`/`ShatterSoundAsset`/`PlaySoftSound`/`SFX_DodgeWhoosh`), added peak-tip-speed whoosh timing keyed strictly on move weight/type, set `bReceivesDecals=false` on characters, updated HUD legend.
- `tools/ue5_build_combat_foundations_assets.py`, `tools/ue5_setup_fab_1p_vfx_sfx.py`, `tools/ue5_export_1p_swing_path.py`, `tools/blender/{retarget_motifect_kick,author_1p_kruber_and_push}.py`, `Content/{Audio,cplomedia_UltimateMedievalWeapons,Art/VFX/Materials,Art/Animations/JohnAshenSpire/FirstPerson,BloodDecals}/`: built 9 Mix/Concurrency/Attenuation assets, 14 curated `cplomedia` SoundCues (47 WAVs, deleted 5 unused `WAV_SwingingBlade001/002/003/006/007`, zero legacy `MS_Ashen_*` refs), `DA_CombatAudioConfig`, `M_Ashen_BladeTrail`, migrated `BloodDecals` (`0` missing deps, demo map deleted), authored Sasuke open-palm `A_John_1P_Exouch_Push` (`shove_delta=34.6cm`, `palm_dots=0.992`) & `A_John_1P_Kruber_L3_Overhead`, centered Motifect `A_John_1P_Kick` (`peak_x=-0.033m`), and switched `ue5_export_1p_swing_path.py` to read/write `DA_Weapon_ArmingSword` directly.
- Flagged Rule-5 test commits (`cf27c9a` + review follow-up): updated `AshenCombatTests.cpp` & `AshenWorldTests.cpp` (`CombatTestRoomShowcase` 8 shots with clean live `L1->L2->L3` capture & non-tautological `BLADE_TRAIL_1P_GEOM`), added `AshenCombat.Foundations.AudioVFXDataAssetAndTrail` (incl. `SA_Combat_3D` 150/80 cm, duplicate/dangling NodeId rejection, non-fallback `SwingPath` check, outward decal placement math) & updated `tools/expected_tests.txt` (28).
- `docs/{DECISIONS,ROADMAP,ASSET_SOURCES,DEVLOG}.md`: recorded Real UE5 Foundations Standard, Kruber 1H Sword flowchart, Sasuke Push, and derived asset sources.

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (28/28 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=85.9, Moved=126.0cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)` (`A15_PIE_CAPTURE`: `l1_live_sweep_align_max_deg=2.39`; `BLADE_TRAIL_1P_GEOM`: `samples=11 tip_span_cm=177.3 section_creates=1` [geometry only, does not prove pixel visibility]; `COMBAT_TEST_ROOM_SHOWCASE`: `shots=8 missing=0`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 699 game-path refs, 33 catalog refs, 84 python files, 34 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.
- Visually inspected `Saved/QA/CombatTestRoom/01..08*.png` (clean live `L3: OVERHEAD CHOP`, Sasuke Push, centered Kick, outward floor BloodDecals, Block+ParrySparks; **blade trail ribbon still not visually visible in `03_TestRoom_H1_HeavySweepAndTrail.png`** — see Known problems).

Not checked:
- Live interactive PIE audio feel (all 14 `cplomedia` cues, peak-speed whoosh sync, `SA_Combat_3D` attenuation & `SConc_CombatSwing` voice limiting), full Kruber 7-node combo chaining feel, and `NM_Client` co-op multicast audio/VFX replication.

Known problems / still broken:
- **1P blade trail ribbon not visible in PIE (`03_TestRoom_H1_HeavySweepAndTrail.png`) — stopped at Two-Attempt Cap (`AGENTS.md` rule 3):** `UAshenBladeTrailComponent` builds live fixed-capacity geometry (`samples=11, tip_span_cm=177.3cm, section_creates=1`) and `M_Ashen_BladeTrail` pins are verified & compiled (`[TRAIL_MAT_OK]`), yet 0 ribbon pixels appear over the near-white test room walls. Claude checked UE 5.9 `BasePassVertexShader.usf:60` (FirstPerson transform runs on translucent materials too) and proposed a 4-variant bisect (`{FirstPerson, None} x {M_Ashen_BladeTrail, opaque engine mat}`) + dark-backdrop check + pixel-delta test — awaiting Hayden's OK before running.
- Enemy 3P animations (AniBearlee / SoerGame) not yet retargeted; cosmetic hit VFX/audio (`ImpactSeedCounter`, `ClampClearOfLocalCamera`) still fire on server authority only until co-op multicast pass (N2); `AshenPIE.A0GripAndReadability` flaked once under load before passing cleanly on re-run (pre-existing).

Needs from Hayden:
- Live PIE playtest & sign-off in `/Game/Maps/L_CombatTestRoom` (Kruber 7-node moveset incl. `H1->H2->L3`, Sasuke open-palm Push, centered Kick, outward blood spray + 22 s fading floor BloodDecals, new `cplomedia` audio system), Rule-5 sign-off on the flagged test commits, and OK to run Claude's 4-variant 1P blade trail bisect + pixel-delta check.

Next step:
- Hayden live PIE playtest in `L_CombatTestRoom` + OK on blade trail bisect.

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
