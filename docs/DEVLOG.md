# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini + Claude (Review) — A3 Branch 1: Floor 1 Nocturnal Goblin Asset, Jaw Rig, Weapons, Anims & Test Room Preview   (branch: a3/goblin-asset-and-anims, commits: 510a1bb..HEAD)

Status: Hayden-approved (live PIE sign-off 2026-12-08 + Rule-5 commits `bcfe3d7`/`2879bb4`/`2ca54bd` & Goblin audit thresholds approved; merged to `main`; animation variety & pack AI behavior calls logged in `docs/DECISIONS.md` for Branch 3)

Changed:
- `docs/{DECISIONS,ART_DIRECTION,ASSET_SOURCES}.md`, `docs/concept/concept_goblin_v1.jpg`: recorded nocturnal Floor 1 Goblin identity (~140–150 cm Skaven hunch, Concept C), Meshy `image_to_3d` ledger (`35 cr`), Rodin Hyper3D staff note, and all rebuild sources.
- `Source/AshenCombat/{Public,Private}/AshenEnemyVisualProfile.{h,cpp}`, `AshenEquipmentComponent`, `AshenEnemyArchetype`, `AshenEnemyCharacter`, `AshenCharacter`, `AshenTestRoomGameMode`, `AshenEditor/AshenEnemy{Anim,AI}Builder`, `Config/DefaultGame.ini`: reusable data-driven `UAshenEnemyVisualProfile` (fail-closed, clears MetaHuman montages with no John fallback), `UAshenEquipmentComponent::TeardownEquipment()` + `SpawnActorDeferred` in `SpawnArenaEnemy()` so Mutable async Hero builds never overwrite Goblins with headless John in live DX12 PIE, `EAshenEnemyRole::Goblin`, `[B]` Test Room 1v1 ↔ 1v3 Goblin preview, `MinBoneSize=2cm` `ConstraintBone1` 13/13 gore-bone PhysicsAsset gate, generalized BlendSpace/Montage/AnimBP builders (`ABP_Ashen_Goblin` with upper-body `A_Goblin_Idle` + `A_Goblin_HandPose_Combat` fingers).
- `tools/blender/{build_goblin_weapons,rig_goblin_ue5}.py`, `tools/pipeline/socket_contract.json`, `tools/ue5_{apply_socket_contract,import_goblin_assets,retarget_goblin_anims,capture_goblin_reel}.py`, `Config/Animation/Goblin_MontageTimings.json`, `Content/Art/{Characters/Monsters/Goblin_Floor1,Meshes/Weapons,Animations/Goblin}/*`, `Content/Data/AI/{VP_Ashen_Goblin_Floor1,DA_Archetype_GoblinSwarmer}.uasset`: Cycles-baked 22k/2K PBR Goblin (`0.00%` ray miss), closed-scowl rest reshape + weighted `jaw` bone (`54` bones, `0` unweighted), forged Cleaver (`54.9 cm`) & Shiv (`46.9 cm`), read-only UE5-verified `weapon_r_socket` (`dot_Z=1.000`, `dot_X=1.000`, wrap `idx=4.66/mid=3.72 cm`), 32 retargeted clips (shieldless 1H idle/8-dir loco, 1H slashes, 95/160 cm windup lunges, forward `+Roll` hunch `head_fwd=+11.4..+26.5 cm`, animated `jaw` on Shout/heavy/hit, clenched fist baked), and textured 30 FPS editor-world preview reel.
- `[RULE-5 REVIEW]` (`bcfe3d7`, `2879bb4` + live-PIE guard commit): new `AshenCombat.AI.GoblinVisualProfileAnimAndTestRoom` test (`expected_tests.txt`=31, checks non-null components, Mutable teardown, Goblin skeleton on all 5 attack montages, 13/13 gore PhysicsAsset, `[B]` 1v1/1v3 preview), live DX12 PIE `[B]` Goblin 35-tick Mutable-overwrite regression check + screenshot (`09_TestRoom_LivePIEGoblin.png`) in `AshenPIE.CombatTestRoomShowcase`, and new Goblin multi-frame audit thresholds (`upright pelvis>=35/head>=72`, `crouched pelvis>=22/head>=38`, `hunch head_fwd>=8.0`, `wrap<=6.5 cm`).

Checked (command → result):
- `tools/blender/bake_meshy_golden.py` & `tools/run_lookdev_studio.ps1 -Name Goblin_Floor1` → `GOLDEN_BAKE_DONE gate_pass=True` (`22,000 tris`, `0.00%` miss), `LOOKDEV_STUDIO_ALL_PASS`.
- `tools/ue5_import_goblin_assets.py` & `tools/ue5_retarget_goblin_anims.py` → `GOBLIN_PHYS_GORE_GATE_OK bodies=47 constraints=46 verified_gore_bones=13/13`, `dot_blade_Z=1.0000 dot_edge_X=1.0000 grip_wrap_cm=(idx=4.66,mid=3.72)`, `GOBLIN_RETARGET_AND_BUILD_ALL_OK clips=32`, `ABP_Ashen_Goblin status=3`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (31/31 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=85.2, Moved=127.8cm, Mutable=True)` & `PASS (6/6 render tests)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 782 game-path refs, 92 python files, 37 listed tests, 0 problems`; `9/9` selftest caught.

Not checked:
- Live PIE visual sign-off by Hayden in `L_CombatTestRoom` (`[B]` 1v1 & 1v3); `Goblin_Floor1_MotionReel.mp4` is an editor-world SceneCapture preview (not live PIE); multi-client `NM_Client` replication; Branch 2 dismemberment / weapon drops.

Known problems / still broken:
- No goblin vocal SFX yet (planned for Branch 3); if Hayden dislikes the Attempt #2 vault-retarget feel in live PIE, pivot to Hayden's goblin mocap per Rule 3 two-attempt cap.

Needs from Hayden:
- Nothing — Branch 1 signed off and merged to `main`.

Next step:
- Branch 2 (`a3/live-dismemberment-and-drops`): `Config/Gore/Goblin.json` plane-cut gibs/stumps, survivable limb loss, physical in-hand weapon drops, Skyrim-style body looting.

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
