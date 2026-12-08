# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini — A2 Branch 1: Enemy 3P Anim Foundation (AniBearlee/SoerGame, AnimBP, Montages, MotionWarping)   (branch: a2/enemy-anim-foundation, commits: 72af896..HEAD)

Status: Checked (retarget + JSON-driven AnimBuilder + build + 29/29 logic + 6/6 real DX12 PIE render + repo checks passed; Claude cold review Blocker #1 & #2–#7/#9–#13/#15–#16 resolved, #8 escalated for Rule-5 sign-off, #14 deferred; visual & no-glint readability sign-off needs Hayden-approved in live PIE)

Changed:
- `AshenSpire.uproject`, `Source/AshenCombat/AshenCombat.Build.cs`, `Source/AshenEditor/AshenEditor.Build.cs`: enabled built-in UE 5.9 `MotionWarping` plugin and AnimGraph/BlueprintGraph editor dependencies.
- `tools/ue5_retarget_enemy_3p.py`, `Config/Animation/Enemy3P_MontageTimings.json`, `Content/Art/Animations/Enemy3P/*`, `docs/ASSET_SOURCES.md`: retargeted 37 curated AniBearlee + SoerGame 3P sword clips onto `SK_Ashen_MetaHuman` via UE 5.9 auto-IKRig (fail-closed root-motion & per-phase `W`/`A`/`R` audit + strict upright grounded gate `pelvis>=55, head>=120, feet>=-15` on all 34 upright clips and grounded crouched gate `pelvis>=30, head>=60, feet>=-15` on the 3 kneeling/crouched clips `Groggy_Loop`/`Groggy_End`/`DashAttack`; `A_Enemy3P_Idle` pelvis `88.4 cm`, head `161.4 cm`, feet `9.9–11.0 cm`) and machine-generated `Enemy3P_MontageTimings.json` as sole timing source (with `AM_Enemy3P_Thrust` backed by upright `A_Enemy3P_Soer_LungeForward`, `0.640 s` windup, zero overrun; deleted unused `A_Enemy3P_Thrust.uasset`).
- `Source/AshenCombat/{Public,Private}/{AshenAnimNotifies,AshenEnemyAnimInstance}.{h,cpp}`, `Source/AshenEditor/{Public,Private}/AshenEnemyAnimBuilder.{h,cpp}`, `tools/ue5_build_enemy_3p_anim_assets.py`: built idempotent `BS_Enemy3P_CombatLocomotion` (23 samples), 14 `DefaultSlot` `AM_Enemy3P_*` Montages from `Enemy3P_MontageTimings.json` (verifying Windup-only `MotionWarping` ends `<= WindupEndSec + 0.01s`, error-logged PlayRate clamp), and compiled `ABP_Ashen_Enemy3P` (`BS_UpToDate`).
- `Source/AshenCombat/{Public,Private}/{AshenCombatComponent,AshenEnemyCharacter,AshenTrainingDummy}.{h,cpp}`, `Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp`, `tools/local_ai/gen_pillar3_foley.py`, deleted `Content/{Art/VFX/NS_Ashen_ParryTell_Glint,Audio/MetaSounds/MS_Ashen_ParryGlint,Audio/Combat/SFX_Combat_ParryGlint}.uasset`: wired humanoid enemies & `AAshenTrainingDummy` onto `ABP_Ashen_Enemy3P` (single-source montage timings on both enemies & dummies, `SlashLeft`→`HeavySlash` `0.68×` & `Thrust`→`AM_Enemy3P_Thrust` upright `Soer_LungeForward` `1.00×`, Chill-at-boundary + mid-phase `0.75×` sync & cursor resync, total-windup `220 cm` Windup-only `MotionWarping` cleared at Active, `MulticastPlayHitReaction` 4-way hit reacts, `COND_SimulatedOnly` `FAshenReplicatedAttackState`); preserved legacy monster (`PackSwarmer`/`HeavyBrute`/`DungeonMiniBoss`) lunges & timings until A3/A4; deleted manual `AddActorWorldOffset` root motion, legacy `SKM_Rival_*`/Manny silent fallbacks, and parry spark glint.
- Flagged Rule-5 test commits (`85498eb`, `5356178`): added `AshenCombat.EnemyAnim.MontageNotifiesWarpAndReplication` (tight `±15 cm` non-bind-pose idle check, Enemy + Dummy single-source timings, legacy monster regression check, `MotionWarpEndSec <= WindupEndSec`, wall-clock & montage `<= 1 frame` sync, `MulticastPlayHitReaction`) in `AshenCombatTests.cpp` & `tools/expected_tests.txt` (29); updated `RagdollAndRespawn`, `JohnAshenSpireStep2LocomotionAndHandPoses` (dropped legacy `UAshenAnimInstance` Rival hand-pose asserts), and `Pillar3MonstersAndRivals`.
- `docs/{DECISIONS,ROADMAP,DEVLOG}.md`: logged Hayden 2026-12-08 A2 decisions.

Checked (command → result):
- `tools/ue5_retarget_enemy_3p.py` (clean Fab-vault staging + cleanup) → `RETARGET_EXIT=0`, `ENEMY3P_RETARGET_OK count=37 report=E:\AshenSpire\Saved\QA\Enemy3P\enemy3p_retarget_report.json timings=E:\AshenSpire\Config\Animation\Enemy3P_MontageTimings.json`.
- `tools/ue5_build_enemy_3p_anim_assets.py` (JSON-driven rebuild) → `ANIM_BUILD_EXIT=0`, `ENEMY_ANIM_BS_OK samples=23`, `ENEMY_ANIM_ABP_OK class=ABP_Ashen_Enemy3P_C status=3`, `ENEMY_ANIM_FOUNDATION_ALL_OK montages=14`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (29/29 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=88.0, Moved=124.6cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 661 game-path refs, 33 catalog refs, 86 python files, 35 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.
- Visually inspected `Saved/QA/CombatTestRoom/01_TestRoom_SpawnOverview.png` (full-height grounded AniBearlee 3P idle stance on both dummies).

Not checked:
- Live interactive PIE motion feel of all 4 humanoid attacks (`SlashRight`, `HeavySlash`, `Overhead`, upright `Soer_LungeForward` `Thrust`), Windup-only MotionWarping feel vs sidesteps, and real multi-client `NM_Client` net execution of `OnRep_ReplicatedAttackState` / `MulticastPlayHitReaction`.

Known problems / still broken:
- Legacy AI brain (`EAshenDuelAIState` `Tick()` switch) and legacy `L_CombatGauntlet` / `FAshenDuelWaveConfig` remain until Branch 2 (`a2/statetree-brain`); enemy 3P fingers use AniBearlee's native hand pose (no separate 3P finger-squeeze override unless Hayden wants one in PIE).

Needs from Hayden:
- Live PIE sign-off in `/Game/Maps/L_CombatTestRoom` (Station B Parry Sparring Dummy & Station A Strike Dummy: AniBearlee/SoerGame 3P swings & hit-reacts, no-glint readability, `SlashLeft`→`HeavySlash` & `Thrust`→`Soer_LungeForward` mapping) + Rule-5 sign-off on `85498eb` & `5356178` (incl. dropping legacy Rival `UAshenAnimInstance` hand-pose assertions).

Next step:
- Hayden live PIE sign-off on `a2/enemy-anim-foundation` → merge to `main` → start Branch 2 (`a2/statetree-brain`, Claude builds, Gemini reviews).

---

## 2026-12-08 — Gemini — Remove Legacy Dismemberment & Fix Bogus Push/Heavy Sparks   (branch: a16/remove-legacy-dismemberment, commits: 0a3c812..HEAD)

Status: Hayden-approved (live PIE sign-off 2026-12-08: Push/Heavy sparks fixed, +35% CameraFeel good, Sasuke Push good, clean full-body ragdoll death confirmed; A1.5 closed, ready for A2)

Changed:
- `Source/AshenCombat/{Public,Private}/AshenEnemyCharacter.{h,cpp}`, `Content/Art/Meshes/Dismemberment/` (deleted 6 static chunk `.uasset`s): deleted legacy static-chunk dismemberment (`TriggerLethalRagdollAndDismember`, `SpawnSeveredPhysicsChunk`, phantom `SM_Enemy_SeveredHelm_01`, `SeveredHelmMesh`/`SeveredArmRMesh`/`SpawnedDebrisActors`/`LastSeveredBone`, hardcoded `UnHideBoneByName` list); replaced with clean full-body `TriggerLethalRagdoll` until real A3 dismemberment & in-hand physical drops land.
- `Source/AshenCombat/Private/{AshenCombatComponent,AshenCombatVFXSubsystem}.cpp`: fixed unblocking Push/Kick hits from passing `bIsGuardBreak=true` (stopped golden guard-break spark showers when pushing unblocking enemies from any angle) and restricted `VFX_SparksMetal` strictly to `HitArmor` (no metal sparks on heavy hits against unarmored flesh).
- Flagged Rule-5 test commit (`547267c`): replaced `AshenCombat.Dismemberment.BodyTermAndRespawn` with `AshenCombat.Death.RagdollAndRespawn` in `AshenCombatTests.cpp` & `tools/expected_tests.txt` (28), and positioned `CombatTestRoomShowcase` Step 5 (`06_TestRoom_SasukePushShove.png`) clear of Station B's sparring ring (`StrikeDummy + (-220, 0, 0)`) so Step 4's parry sparks don't contaminate shot 06.
- `docs/{DECISIONS,ROADMAP,DEVLOG}.md`: recorded Hayden live-PIE sign-off (**A1.5** closed), non-lethal live dismemberment + separable Meshy limbs + bloody stumps/pools, in-hand-only physical drops + Skyrim-style body looting, legacy dismemberment deletion, and Option A build order (**A2** Enemy AI/3P Fab anims active next → **A3** Goblin slice + real Dismemberment/Drops).

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (28/28 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=84.8, Moved=129.0cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`; after the Step 5 camera-position tweak in `AshenWorldTests.cpp`, `.\tools\run_checks.ps1 -Render` → `[BUILD] PASS`, `PIE telemetry OK (FPS=84.9, Moved=128.3cm, Mutable=True)` & `PASS (6/6 render tests succeeded, 0 automation warnings/errors)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 693 game-path refs, 33 catalog refs, 84 python files, 34 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.
- Hayden live PIE sign-off in `/Game/Maps/L_CombatTestRoom` (sparks fixed, `+35%` CameraFeel good, Sasuke Push good, clean full-body death).

Not checked:
- Claude cold review on `a16/remove-legacy-dismemberment` and explicit merge of the `a16/*` chain into `main`.

Known problems / still broken:
- Enemy full-body death ragdoll falls stiff ("rigor mortis", Hayden PIE 2026-12-08 — physics-asset joint/damping tuning parked in Polish list, not urgent); enemy 3P animations (AniBearlee / SoerGame) not yet retargeted; cosmetic hit VFX/audio remain server-authority-only until co-op multicast pass.

Needs from Hayden:
- Explicit Rule-5 sign-off on `547267c` (and whether to merge `a16/remove-legacy-dismemberment` into `main` or branch A2 directly from it) at the start of the next chat.

Next step:
- Start **A2** in a fresh chat: retarget AniBearlee/SoerGame 3P combat clips onto the enemy rig + minimal AnimBP montage slot/Motion Warping + StateTree AI + `UAshenCombatDirectorSubsystem` wiring.

---

## 2026-12-08 — Gemini — Blade Trail Bisect/Fix, Reusable Per-Node CameraFeel, Meaty SFX & Floor Blood Clusters   (branch: a16/combat-polish-and-trail-bisect, commits: 98ae978..HEAD)

Status: Checked (build + 28/28 logic + 6/6 real DX12 PIE render incl. frozen-frame blade trail pixel-delta gate + repo checks passed; visual & audio feel sign-off needs Hayden-approved in live PIE)

Changed:
- `Source/AshenCombat/Private/AshenBladeTrailComponent.cpp`, `tools/ue5_build_combat_foundations_assets.py`, `Content/Art/VFX/Materials/M_Ashen_BladeTrail.uasset`: ran Claude's 4-variant PIE bisect (`FirstPerson`/`None` × `M_Ashen_BladeTrail`/`BasicShapeMaterial`), proving `BasicShapeMaterial` rendered while pale ~10%-opacity `M_Ashen_BladeTrail` vanished against near-white walls and horizontal sweeps sat edge-on; rebuilt `M_Ashen_BladeTrail` as a high-contrast dual-band dark-charcoal wake + 3.0× gleaming silver edge and added a crossed perpendicular outer-edge strip inside the single fixed-capacity mesh section (`section_creates=1`).
- `Source/AshenCombat/{Public,Private}/{WeaponDataAsset,AshenCharacter}.{h,cpp}`, `Content/Data/Weapons/DA_Weapon_ArmingSword.uasset`, `tools/blender/author_1p_kruber_and_push.py`, `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_{Kruber_L3_Overhead,Exouch_Push}.uasset`: added reusable data-driven `FAshenComboCameraFeel` on `FAshenComboNode` (windup pitch/roll/FOV anticipation, active pitch/roll/FOV/lunge, hit-confirm kick) authored across all 7 Kruber nodes (+35% intensity pass) and wired local-viewer-only in `CalcCamera`; re-authored `L3` Overhead to chamber cleanly above the viewport (`tip_z_span=193.6 cm`, `-95.2..+98.3 cm`) and Sasuke `Push` with natural knuckle-to-camera right wrist (`shove_delta=27.6 cm`, `min_signed_clear=4.53 cm`, `palm_dots=0.999`, zero snap or clipping).
- `Source/AshenCombat/{Public,Private}/{AshenCombatAudioConfig,AshenAudioSubsystem,AshenCombatComponent,AshenEnemyCharacter,AshenDestructibleProp}.{h,cpp}`, `Content/Audio/{Combat/Fab/SC_Ashen_Fab_{HitFlesh,HitFleshHeavy,PostureBreak,PropShatter},Mix/SConc_CombatImpact}.uasset`, `Content/Data/Audio/DA_CombatAudioConfig.uasset`: replaced attack-stat `HitArmor` routing with target `bHasMetalArmor`/`bHasMetalHelm` checks so fleshy/gambeson targets play 100%-flesh dual-layered `HitFlesh` / `HitFleshHeavy` (`SoundNodeMixer` cut + deep meat thud, zero wooden shield WAVs) and metallic `PostureBreak`; added `90 ms` `PropShatter` cooldown + `SConc_CombatImpact` `MaxCount=2` + softened woody `PropShatter` (`0.48..0.58`) preventing Fireball multi-crate ear blowouts.
- `Source/AshenCombat/{Public,Private}/AshenCombatVFXSubsystem.{h,cpp}`: restricted vertical-drip `MI_Blood_Trail` strictly to vertical walls oriented along `-WorldUp`; living floor hits spawn tighter damage-scaled (`0.80×..2.20×`) `MI_Blood_Splatter` multi-splat clusters (60 s lifetime, 48-decal ring buffer), reserving large `MI_Blood_PoolFootprints` pools strictly for lethal kills.
- Flagged Rule-5 test commit (`c7de077`): updated `AshenCombatTests.cpp` (16 events incl. `HitFleshHeavy`, `PropShatter` cooldown, 60 s / 48-cap / damage-scaled cluster blood decal checks) and `AshenWorldTests.cpp` + `AshenWorld.Build.cs` (`ImageWrapper` frozen-frame shown-vs-hidden `BLADE_TRAIL_1P_PIXEL_DELTA` gate in `CombatTestRoomShowcase`).

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (28/28 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=83.2, Moved=132.8cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 705 game-path refs, 33 catalog refs, 84 python files, 34 listed tests, 101 doc links, 0 problems`.
- Visually inspected `Saved/QA/CombatTestRoom/{03,04,06,08}*.png` (visible silver/charcoal blade trail on `04` L3 & `03` H1, open left palm cleanly on the camera side of the horizontal steel blade with zero clipping on `06` Sasuke Push, clean living floor splatters on `08`).

Not checked:
- Live interactive PIE feel of all 7 `CameraFeel` profiles, dual-layered `HitFlesh`/`HitFleshHeavy` audio mix, Fireball multi-crate explosion loudness, and Claude cold review on `a16/combat-polish-and-trail-bisect`.

Known problems / still broken:
- Enemy 3P animations (AniBearlee / SoerGame) not yet retargeted; cosmetic hit VFX/audio remain server-authority-only until co-op multicast pass; `AshenPIE.A0GripAndReadability` flaked once on missing screenshots before passing cleanly on re-run (pre-existing).

Needs from Hayden:
- Live PIE playtest & sign-off in `/Game/Maps/L_CombatTestRoom` + Rule-5 sign-off on the flagged test commit + confirm whether to run a Claude cold-review pass before merging.

Next step:
- Hayden live PIE playtest of `a16/combat-polish-and-trail-bisect` in `L_CombatTestRoom`.
