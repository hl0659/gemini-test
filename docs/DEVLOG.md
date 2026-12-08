# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Claude — A2 Branch 2: StateTree brain + Director + Aggression/Defense archetypes, Gauntlet deleted   (branch: a2/statetree-brain, commits: f132101..079b8cd)

Status: Unverified (not compiled — `run_checks.ps1` needed approval this session; assets not built)

Changed:
- `AshenEnemyArchetype.{h,cpp}`: sole enemy config (Aggression/Defense + weights, poise/timing, vitals, visuals, ranged band); pure `EvaluateTemperament`; `Validate()` bounds (reaction floor 0.15 s kept).
- `AshenAIController.{h,cpp}`, new `AshenEnemyStateTree.{h,cpp}`: thin controller (StateTree AI comp, Sight+Damage perception, Crowd following) + C++ evaluator/4 conditions/5 tasks; `EAshenDuelAIState` + tick switch deleted.
- `AshenEnemyCharacter`, `AshenGameMode`, `AshenHUD`, `AshenCharacter`, Test-room/Dungeon GameModes: `ApplyArchetype`; Gauntlet wave flow removed. `AshenCombatComponent`: one-shot off-screen extra windup.
- New `AshenEditor/AshenEnemyAIBuilder` + `tools/ue5_build_enemy_ai_assets.py`; `DefaultGame.ini` `/Game/Data/AI` AlwaysCook.
- `[RULE-5 REVIEW]` `079b8cd`: 2 Gauntlet tests → `AI.ArchetypeTemperamentAndDataAssets` + `AI.StateTreeDirector1v3Party`; 4 tests ported off wave config.

Checked (command → result):
- `python tools/check_repo.py` → `[CHECK_REPO] FAIL - 11 problem(s)`, all `[game-path] /Game/Data/AI/...` (assets not built yet); no test-list mismatch reported.

Not checked:
- C++ build, builder run, logic/render tests, PIE — none run by Claude. `DashAttack` and enemy dodge not wired (no `EAshenAttackVector` / anim). Real NavMesh Crowd movement (tests are NavMesh-less).

Known problems / still broken:
- Delete pending (no `git rm` access): `Source/AshenCombat/{Public/AshenDuelWaveDataAsset.h,Private/AshenDuelWaveDataAsset.cpp}`, `Content/Maps/L_CombatGauntlet.umap` (unreferenced; compiles standalone).
- Bare-spawned enemies (no `ApplyArchetype`) keep the BeginPlay baseline vitals; the brain uses the role-default archetype.

Needs from Hayden:
- Rule-5 sign-off on `079b8cd`; decide whether `DashAttack` gets its own attack vector (A2 Branch 3?).

Next step:
- Gemini: run builder, `git rm` the 3 files, `.\tools\run_checks.ps1 -All`, cold review.

---

## 2026-12-08 — Gemini — A2 Branch 1: Enemy 3P Anim Foundation (AniBearlee/SoerGame, AnimBP, Montages, MotionWarping)   (branch: a2/enemy-anim-foundation, commits: 72af896..HEAD)

Status: Hayden-approved (live PIE sign-off 2026-12-08: dual-hand grip fixed, standing parry recoil vs kneeling posture break works, horizontal Thrust lunge & 1.00 s pacing approved, Rule-5 test commits 85498eb/5356178/3250618 approved; merged to `main`, starting Branch 2 `a2/statetree-brain`)

Changed:
- `AshenSpire.uproject`, `Source/AshenCombat/AshenCombat.Build.cs`, `Source/AshenEditor/AshenEditor.Build.cs`: enabled built-in UE 5.9 `MotionWarping` plugin and AnimGraph/BlueprintGraph editor dependencies.
- `tools/ue5_retarget_enemy_3p.py`, `Config/Animation/Enemy3P_MontageTimings.json`, `Content/Art/Animations/Enemy3P/*`, `docs/ASSET_SOURCES.md`: retargeted 37 curated AniBearlee + SoerGame 3P sword clips onto `SK_Ashen_MetaHuman` via UE 5.9 auto-IKRig (fail-closed root-motion & per-phase `W`/`A`/`R` audit + strict upright grounded gate `pelvis>=55, head>=120, feet>=-15` on all 34 upright clips and crouched gate `pelvis>=30, head>=60, feet>=-15` on `Groggy_Loop`/`Groggy_End`/`DashAttack`; `A_Enemy3P_Thrust` backed by chest-height horizontal `AS_LungeForward` with baked `130.0 cm` Windup-only `+Y` root-motion lunge `W=130.0 A=0.0 R=0.0`) and machine-generated `Enemy3P_MontageTimings.json` as sole timing source.
- `Source/AshenCombat/{Public,Private}/{AshenAnimNotifies,AshenEnemyAnimInstance}.{h,cpp}`, `Source/AshenEditor/{Public,Private}/AshenEnemyAnimBuilder.{h,cpp}`, `tools/ue5_build_enemy_3p_anim_assets.py`: built idempotent `BS_Enemy3P_CombatLocomotion` (23 samples), 14 `DefaultSlot` `AM_Enemy3P_*` Montages with `HermiteCubic` blend-in/out (`0.36–0.38 s` attack BlendOut), `BakeWindupRootMotionLunge`, `A_Enemy3P_HandPose_Combat` (`A_John_Grip_ArmingSword` right + mirrored `A_John_Hand_OffhandReady` left, `0.000 deg` parity, `2.20–2.84 cm` hilt wrap), and compiled `ABP_Ashen_Enemy3P` (`BS_UpToDate`) with post-`DefaultSlot` `LayeredBoneBlend` on `hand_r`/`hand_l` children.
- `Source/AshenCombat/{Public,Private}/{AshenCombatComponent,AshenEnemyCharacter,AshenTrainingDummy}.{h,cpp}`, `Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp`, `tools/local_ai/gen_pillar3_foley.py`, deleted `Content/{Art/VFX/NS_Ashen_ParryTell_Glint,Audio/MetaSounds/MS_Ashen_ParryGlint,Audio/Combat/SFX_Combat_ParryGlint}.uasset`: wired humanoid enemies & `AAshenTrainingDummy` onto `ABP_Ashen_Enemy3P` (single-source montage timings, windup floors `0.46/0.46/0.50/0.58 s`, `0.42 s` Hermite return-to-guard on `Recovery → Idle`, dummy 4-attack cycle `SlashRight → Thrust → SlashLeft → Overhead` at `SparSwingIntervalSeconds=1.00 s`, standing Timed Parry recoil `IsParriedStagger()` vs kneeling Posture Break `IsKneelingPostureBreak()`, Chill-at-boundary + mid-phase `0.75×` sync, total-windup `220 cm` Windup-only `MotionWarping`, `MulticastPlayHitReaction`, `COND_SimulatedOnly` `FAshenReplicatedAttackState`); preserved legacy monster lunges/timings until A3/A4; deleted manual `AddActorWorldOffset` root motion, legacy `SKM_Rival_*`/Manny fallbacks, and parry glint.
- Flagged Rule-5 test commits (`85498eb`, `5356178`, `3250618`): `AshenCombat.EnemyAnim.MontageNotifiesWarpAndReplication` verifies live `ABP_Ashen_Enemy3P` right-hand finger wrap (`<= 3.8 cm` to `weapon_r_socket` grip axis), root-motion `Thrust`, standing Timed Parry vs kneeling Posture Break, tight `±15 cm` non-bind-pose idle, Enemy + Dummy single-source timings, legacy monster regression, `MotionWarpEndSec <= WindupEndSec`, wall-clock & montage `<= 1 frame` sync, and `MulticastPlayHitReaction`.
- `docs/{DECISIONS,ROADMAP,DEVLOG}.md`: logged Hayden 2026-12-08 A2 decisions and PIE #1/#2 calls.

Checked (command → result):
- `tools/ue5_retarget_enemy_3p.py` → `RETARGET_EXIT=0`, `ENEMY_ANIM_LUNGE_BAKED A_Enemy3P_Thrust dist=130.0cm window=[0.10..0.64s] keys=65`, `A_Enemy3P_Thrust dur=2.133s rm=True root=130.0cm (W=130.0 A=0.0 R=0.0) active=[0.640..0.780]`.
- `tools/ue5_build_enemy_3p_anim_assets.py` → `ANIM_BUILD_EXIT=0`, `ENEMY_ANIM_HANDPOSE_OK right=107 left=107`, `ENEMY_ANIM_ABP_OK class=ABP_Ashen_Enemy3P_C status=3`, `ENEMY_ANIM_FOUNDATION_ALL_OK montages=14`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (29/29 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=80.6, Moved=139.0cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 663 game-path refs, 33 catalog refs, 86 python files, 35 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.

Not checked:
- Live interactive PIE check of the baked horizontal `Thrust` lunge, `0.42 s` Hermite guard return, and `1.00 s` dummy cadence; real multi-client `NM_Client` net execution of `OnRep_ReplicatedAttackState` / `MulticastPlayHitReaction`.

Known problems / still broken:
- Legacy AI brain (`EAshenDuelAIState` `Tick()` switch) and legacy `L_CombatGauntlet` / `FAshenDuelWaveConfig` remain until Branch 2 (`a2/statetree-brain`).

Needs from Hayden:
- Nothing — Branch 1 signed off and merged to `main`.

Next step:
- Start Branch 2 (`a2/statetree-brain`, Claude builds, Gemini cold-reviews): UE 5.9 StateTree + C++ tasks/evaluators, Detour Crowd, any-player perception, `UAshenCombatDirectorSubsystem` + `Aggression`/`Defense` archetypes, delete legacy `EAshenDuelAIState` `Tick` switch & `L_CombatGauntlet` / `FAshenDuelWaveConfig`.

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
