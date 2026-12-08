# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini — A2 Branch 3: Squad Barks, VT2 Off-Screen Warning, DashAttack, 1P/3P Idle Cleanup & Live TestRoom 1v1/1v3 Arenas   (branch: a2/squad-barks-testroom, commits: 8d234d1..c65fa71)

Status: Checked (built, rebuilt assets, 30/30 logic + 6/6 render PASS; awaiting Claude cold review + Hayden combined A2 live PIE sign-off)

Changed:
- `WeaponDataAsset.{h,cpp}`, `AshenGameplayTags.{h,cpp}`, `AshenCombatComponent.cpp`, `AshenEnemyCharacter.cpp`, `AshenEnemyStateTree.cpp`, `AshenEnemyAIBuilder.cpp`, `Content/Data/AI/DA_Archetype_{Frontliner,Skirmisher}.uasset`: added `EAshenAttackVector::DashAttack` + `Combat.Attack.DashAttack` (`AM_Enemy3P_DashAttack`, `IdealStopDistCm=195`, `MaxTotalWarpCm=360`) strictly as a long-range gap-closer (`340..580 cm`, never in combos/feints) alongside medium-range `Thrust` (`195..340 cm`).
- `AshenCombatDirectorSubsystem.{h,cpp}`, `AshenEnemyCharacter.{h,cpp}`, `AshenEnemyStateTree.cpp`, `AshenEnemyAIBuilder.{h,cpp}`, `Content/Data/AI/DT_AshenSquadBarks.uasset`, `AshenHUD.{h,cpp}`: added `/Game/Data/AI/DT_AshenSquadBarks` (10 rows), server-side per-squad cooldown throttle (`TrySelectSquadBarkRow`), `FName`-only `MulticastPlaySquadBark`, and bottom-center HUD subtitle stack (cap 3).
- `AshenCharacter.{h,cpp}`, `AshenHUD.{h,cpp}`, `AshenEnemyStateTree.cpp`: replaced `MulticastPlayOffScreenTell` with targeted-player-only `ClientNotifyOffScreenThreat` (VT2-style directional screen-edge darkening vignette + quiet `0.24` positional cue for both melee and Fireball off-screen attacks).
- `AshenCharacter.cpp`, `AshenEnemyAnimBuilder.cpp`, `Content/Art/Animations/Enemy3P/*`: removed crouched 3P combat idle & 3P idle fidget from local 1P viewer (`IsLocalFirstPersonViewer()` keeps upright `A_John_Neutral_Stand_Idle_Loop` while co-op peers keep armed 3P idle; Rule-6 error log on missing `Anim1P_GuardIdle`); switched all 5 speed-0 samples in `BS_Enemy3P_CombatLocomotion` to 1H sword-only `A_John_Combat_Idle_01`.
- `AshenTestRoomGameMode.{h,cpp}`, `tools/ue5_build_combat_test_room.py`, `Content/Maps/L_CombatTestRoom.umap`: added full-hall `NavMeshBoundsVolume` (dynamic NavMesh), `spar_swing_interval_seconds=1.0`, Station D (1v1 Duel) & Station E (1v3 RPG Party: Frontliner + Skirmisher + Fireball Mage) pads + `[V]`/`[N]`/`[X]`/`[G]` arena lifecycle + HUD prompts (still 0 non-dummy enemies on BeginPlay).
- `[RULE-5 REVIEW]` (`c65fa71`): added `AshenCombat.AI.SquadBarksOffScreenDashAndTestRoom` in `AshenCombatTests.cpp` & `tools/expected_tests.txt` (30) and included `EAshenAttackVector::DashAttack` in `MontageNotifiesWarpAndReplication`.

Checked (command → result):
- `tools/ue5_build_enemy_ai_assets.py` → `AI_BUILD_EXIT=0`, `ENEMY_AI_BUILD ALL_OK (archetypes=1 statetree=1 barks=1)` (`DT_AshenSquadBarks rows=10`).
- `tools/ue5_build_enemy_3p_anim_assets.py` → `ANIM_BUILD_EXIT=0`, `ENEMY_ANIM_BS_OK samples=23`, `ENEMY_ANIM_ABP_OK class=ABP_Ashen_Enemy3P_C status=3`.
- `tools/ue5_build_combat_test_room.py` → `TESTROOM_BUILD_EXIT=0`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (30/30 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=75.1, Moved=156.6cm, Mutable=True)` & `PASS (6/6 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 692 game-path refs, 33 catalog refs, 87 python files, 36 listed tests, 101 doc links, 0 problems`; `9/9 planted violations caught`.

Not checked:
- Live interactive PIE feel of Station D (1v1), Station E (1v3 RPG Party on real NavMesh), `DashAttack` long-range lunge blend-in, VT2 directional screen-edge vignette brightness/width, squad bark subtitle readability, and `A_John_Combat_Idle_01` NPC sword stance; real multi-client `NM_Client` co-op RPC execution; Claude cold review (pending next).

Known problems / still broken:
- `A_Enemy3P_DashAttack` starts from a crouched sprint pose (may show a brief blend-in transition from upright idle — judge in live PIE).
- Test Room `[V]`/`[N]`/`[X]`/`[G]` arena triggers currently fire locally via `OnDungeonInputAction` (fine for solo/listen-server PIE; remote co-op clients would need server RPCs if Test Room is ever used in networked multi-client sessions).

Needs from Hayden:
- Combined live PIE sign-off on A2 Branches 2 + 3 in `/Game/Maps/L_CombatTestRoom` (1v1 & 1v3 live arenas) + Rule-5 sign-off on `079b8cd`, `1cf138f`, and `c65fa71`.

Next step:
- Peer Claude cold review of `a2/squad-barks-testroom`, then Hayden live PIE playtest in `L_CombatTestRoom` and merge of Branches 2 + 3 into `main` to close A2.

---

## 2026-12-08 — Claude + Gemini (Review) — A2 Branch 2: StateTree brain + Director + Aggression/Defense archetypes, Gauntlet deleted   (branch: a2/statetree-brain, commits: f132101..1cf138f)

Status: Checked (Claude built, Gemini cold-reviewed + built assets + verified; awaiting Hayden live PIE & Rule-5 sign-off)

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
