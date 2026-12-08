# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini — A2 Branch 3: Squad Barks, VT2 Off-Screen Warning, Flanking, Athletic 3P Loco & Disciplined Caster Kit   (branch: a2/squad-barks-testroom, commits: 8d234d1..HEAD)

Status: Hayden-approved (live PIE sign-off 2026-12-08 + Rule-5 commits `079b8cd`/`1cf138f`/`c65fa71`/`102bcdd`/`b70d4d6`/`efcb882`/`27d254a` approved; merged with `a2/statetree-brain` into `main` to close Milestone A2)

Changed:
- `AshenEnemyArchetype`, `AshenGameplayTags`, `AshenEnemyStateTree`, `AshenEnemyCharacter`, `AshenFireballProjectile`, `AshenEnemyAIBuilder`, `Content/Data/AI/*`: systemic caster friendly-fire schema (`FriendlyFireSplashRadiusCm`, `ProjectileCorridorRadiusCm`, `bRequiresClearSightline`, `bRespectsFriendlyFire`), `DA_Archetype_FireballMage` 2-spell kit (`Fireball` AoE when isolated + single-target `FireBolt` `0 cm` splash / `75 cm` corridor when allies are in melee via `PickClearRangedSpell`), active lateral sightline-seeking (`FindBestSightlineVantage`), and 100% planted casting (`StopMovementImmediately`, `MaxWalkSpeed=0`, `0.28 s` `MontageCastEmber` blend-out on completion).
- `WeaponDataAsset`, `AshenCombatComponent`, `AshenCombatDirectorSubsystem`, `AshenCharacter`, `AshenHUD`, `AshenEnemyAnimBuilder`, `AshenTestRoomGameMode`, `L_CombatTestRoom.umap`: differentiated gap-closers (`Frontliner`=`Thrust` `195..330 cm`, `Skirmisher`=`DashAttack` `320..560 cm` flank-gated) + squad cooldown (`2.8 s`), wide `±115°/±145°` flanking orbit, living-ally-aware `DT_AshenSquadBarks` (`15` rows incl. `LastSurvivor` panic & `AllyFell`), VT2 directional off-screen edge darkening + quiet cue, local-1P upright idle + `LookDownEyeOffsetCm=(17,0,9)`, athletic 8-dir 1H-sword walk/run + upper-body `A_John_Combat_Idle_01` blend (AniBearlee shield clips kept on disk for future Sword-and-Shield Rival Climbers), fail-closed TestRoom NavMesh (`4/4` verified) + Station D (1v1) & Station E (1v3).
- `[RULE-5 REVIEW]` (`c65fa71`, `102bcdd`, `b70d4d6`, `efcb882`, caster-discipline test commit): `AshenCombat.AI.SquadBarksOffScreenDashAndTestRoom` (`expected_tests.txt`=30; covers caster friendly-fire clearance, `FireBolt` fallback, active sightline-seeking, planted casting + montage stop, differentiated gap-closers, `360 cm` warp clamp, `LastSurvivor` panic, VT2 classifier, TestRoom 1v1/1v3).

Checked (command → result):
- `ue5_build_enemy_ai_assets.py` / `ue5_build_enemy_3p_anim_assets.py` / `ue5_build_combat_test_room.py` → `AI_BUILD_EXIT=0` (`DT_AshenSquadBarks rows=15`), `ANIM_BUILD_EXIT=0` (`samples=23`, `ABP status=3`), `TESTROOM_BUILD_EXIT=0` (`NAVMESH_BUILD_OK verified_points=4/4`, `ppv=1 nav_vol=1`).
- `.\tools\run_checks.ps1 -All` & `check_repo.py` → `[BUILD] PASS`, `30/30 logic` & `6/6 render` (`FPS=80.5`, `0` warnings/errors), `0 problems`, `9/9` selftest caught.

Not checked:
- Live PIE check of Pyromancer `FireBolt` melee fallback, active lateral sightline-seeking, planted cast feet/montage stop, and `LookDownEyeOffsetCm=(17,0,9)`; multi-client `NM_Client` RPCs.

Known problems / still broken:
- `A_Enemy3P_DashAttack` starts crouched (judge on flanking Skirmisher in PIE); Test Room `[V]`/`[N]`/`[X]`/`[G]` & `GetAuthGameMode` HUD prompt are host/solo-only (tracked in `ROADMAP.md`).

Needs from Hayden:
- Nothing — Milestone A2 signed off and merged to `main`.

Next step:
- Start **A3 — Goblin pack vertical slice** (free concept preview first before any Meshy spend; optional Infra #3 Git LFS first if Hayden wants).

---

## 2026-12-08 — Claude + Gemini (Review) — A2 Branch 2: StateTree brain + Director + Aggression/Defense archetypes, Gauntlet deleted   (branch: a2/statetree-brain, commits: f132101..1cf138f)

Status: Hayden-approved (Claude built, Gemini cold-reviewed + built assets + verified; combined live PIE & Rule-5 sign-off 2026-12-08, merged to `main` with `a2/squad-barks-testroom`)

Changed:
- `AshenEnemyArchetype.{h,cpp}`, `Content/Data/AI/DA_Archetype_*.uasset` (6 archetypes): sole enemy config (`Aggression`/`Defense` + weights, poise/timing, vitals, visuals, ranged band); pure `EvaluateTemperament`; `Validate()` keeps `0.15 s` reaction floor.
- `AshenAIController.{h,cpp}`, `AshenEnemyStateTree.{h,cpp}`, `Content/Data/AI/ST_Ashen_HumanoidCombat.uasset`: thin controller (`UStateTreeAIComponent`, Sight+Damage perception, `UCrowdFollowingComponent`, any-player co-op targeting) + C++ evaluator/4 conditions/5 tasks; legacy `EAshenDuelAIState` `Tick()` switch deleted.
- `AshenEnemyCharacter.{h,cpp}`, `AshenGameMode.{h,cpp}`, `AshenHUD.{h,cpp}`, `AshenCharacter.cpp`, Test-room/Dungeon GameModes, `AshenCombatComponent.{h,cpp}`: `ApplyArchetype`; deleted obsolete `L_CombatGauntlet.umap` & `AshenDuelWaveDataAsset.{h,cpp}`; one-shot off-screen `+0.15 s` extra windup on melee & Fireball cast.
- `AshenEditor/AshenEnemyAIBuilder.{h,cpp}` (`PropertyBindingUtils`), `tools/ue5_build_enemy_ai_assets.py`, `Config/DefaultGame.ini` `/Game/Data/AI` AlwaysCook.
- Gemini cold-review fixes (`fc9764f`): `InInstigator` C4458 fix, `FAshenST_EmptyInstanceData` for UE 5.9 StateTree compile, feint follow-up token-kind cap + off-screen tell, mid-cast `RangedCast` peel publication, off-screen `+0.15 s` windup on `TriggerRivalEmberCast`.
- `[RULE-5 REVIEW]` (`079b8cd`, `1cf138f`): 2 Gauntlet tests → `AI.ArchetypeTemperamentAndDataAssets` + `AI.StateTreeDirector1v3Party`; 4 tests ported off wave config; `SpawnTestArenaFloor` for real `MOVE_Walking` friction in AI tests; pause AI in manual player/clash combat tests & `500 cm` clash setup spacing clear of `MotionWarping`.

Checked (command → result):
- `tools/ue5_build_enemy_ai_assets.py` → `AI_BUILD_EXIT=0`, `ENEMY_AI_ARCHETYPES OK 6/6`, `ENEMY_AI_STATETREE_OK ST_Ashen_HumanoidCombat schema=StateTreeAIComponentSchema states=6 ready=1`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (29/29 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=73.6, Moved=159.7cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 685 game-path refs, 33 catalog refs, 87 python files, 35 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.

Not checked:
- Live interactive PIE combat feel of StateTree + Detour Crowd on a real NavMesh (unit tests run NavMesh-less direct steer), multi-client `NM_Client` co-op replication, and `AM_Enemy3P_DashAttack` / enemy dodge (not wired yet).

Known problems / still broken:
- Bare-spawned enemies (no `ApplyArchetype`) keep BeginPlay baseline vitals while the brain uses the role-default archetype.
- `AshenSpire.uproject` emits a non-fatal UBT warning because `AshenEditor` links `PropertyBindingUtils` (left `.uproject` untouched pending plugin-rule sign-off).

Needs from Hayden:
- Live PIE sign-off on `a2/statetree-brain` (e.g. `L_DungeonGym` live Rival Climbers + `L_CombatTestRoom` regression check).
- Rule-5 sign-off on `079b8cd` & `1cf138f`.
- Design call: should `AM_Enemy3P_DashAttack` (3.2 m sprint gap-closer) get its own `EAshenAttackVector` in Branch 3 (currently `Thrust` 130 cm horizontal lunge is the gap-closer)?

Next step:
- Merge `a2/statetree-brain` to `main` after Hayden approval, then start Branch 3 (`a2/squad-barks-testroom`: DataTable squad barks → HUD subtitles + 1v1 Duel & 1v3 RPG Party stations in `L_CombatTestRoom` + render presets).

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
