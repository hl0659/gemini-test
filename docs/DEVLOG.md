# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini + Claude (Review) — A3 Branch 3: Nocturnal Goblin Pack AI, Morale Break, Roar, Stall Fixes & Loot Tables   (branch: a3/goblin-pack-ai-and-slice, commits: b94b90f..HEAD)

Status: Checked (visual sign-off & `[RULE-5 REVIEW]` commits `03fc5ad`/`c8b0fc8`/`b274ac9` await Hayden in live PIE)

Changed:
- `Source/AshenCombat/{Public,Private}/AshenCombatDirectorSubsystem.{h,cpp}`, `AshenAIController.{h,cpp}`, `AshenEnemyStateTree.{h,cpp}`, `AshenEnemyCharacter.{h,cpp}`, `AshenCombatComponent.{h,cpp}`, `AshenAudioSubsystem.{h,cpp}`, `AshenEnemyArchetype.h`, `AshenEnemyVisualProfile.h`, `AshenLootTypes.{h,cpp}`, `AshenTestRoomGameMode.{h,cpp}`, `AshenGameMode.{h,cpp}`, `AshenWorld/AshenDungeon{Builder,LayoutGenerator}.{h,cpp}`, `Config/DefaultGame.ini`: fixed all 4 mid-fight Goblin stall causes (species-gated human barks, `bUseWideFlankOrbit=false`, NavMesh-projected `MoveTowardLocation` return-code retry, `RequestSlot` `Front`-slot promotion + disarmed retreat); tuned `DA_Archetype_GoblinSwarmer` (`Walk=455`/`Chase=690 cm/s`, `Aggression=0.92`, `Defense=0`, `BlockWeight=0`); added Director co-op shared encounter budget (`2` solo / `3` duo per-squad), bounded `0.80 s` `FAshenST_FeralRoar` (initial detect + disengage chase-rally), deterministic seeded 50/50 morale break (`FleePermanently` at catchable `455 cm/s` inside home bounds vs `RegroupWithReinforcements` synchronous spawn & no re-roll), sole-source `UAshenLootTableDataAsset`s across all enemy roles, and ~8-goblin packs in `L_CombatTestRoom` (`[B]` cycles 1v1/1v3/1v8), `L_DungeonGym` (`[B]` NavMesh-projected on-demand), and `L_MiniDungeon` (Guardhouse 5 / Deep Crypt 8).
- `tools/ue5_retarget_goblin_anims.py`, `tools/ue5_build_enemy_ai_assets.py`, `Source/AshenEditor/AshenEnemy{AI,Anim}Builder.{h,cpp}`, `Content/Art/Animations/Goblin/*`, `Content/Data/AI/*`: retargeted 4 owned-vault 1H/leap clips (`A_Goblin_{SlashRight,SlashLeft,Overhead}_Alt`, `A_Goblin_LeapAttack` with `165 cm` windup leap; `$0` spend), rebuilt `BS_Goblin_CombatLocomotion` to `690 cm/s`, `ST_Ashen_HumanoidCombat` (`8` states), `VP_Ashen_Goblin_Floor1` (Cleaver + Shiv mix, variant montages, placeholder Hound-snarl `FeralRoarSFX`), and 3 `DA_LootTable_*` assets.
- Claude cold-review fixes (`cf5613a`, `9120818`, `c8b0fc8`, `b274ac9`): fixed all 3 Blockers (strong `LoadedVisualProfileMontages` GC root, replicated `AttackSwingIndex` for co-op swing/leap sync, replicated `WeaponVariantIndex`) + Should-Fixes S1–S7 + Nits (0 Blockers remaining on follow-up review).
- `[RULE-5 REVIEW]` (`03fc5ad`, `c8b0fc8`, `b274ac9`): updated `ST_Ashen_HumanoidCombat` expected state count (`6 -> 8`); added `AshenCombat.AI.GoblinPackMoraleRoarStallAndLoot` & `AshenWorld.DungeonLoop.GoblinPackRoomsAndReinforcements` (`tools/expected_tests.txt`=34) and Step 10 live DX12 PIE 8-goblin capture (`11_TestRoom_GoblinPack8.png`) in `AshenPIE.CombatTestRoomShowcase`.

Checked (command → result):
- `tools/ue5_retarget_goblin_anims.py` & `tools/ue5_build_enemy_ai_assets.py` → `GOBLIN_ANIM_FOUNDATION_ALL_OK montages=16`, `ENEMY_AI_LOOT_TABLE_OK` (6/4/3), `ENEMY_AI_ARCHETYPES OK 7/7`, `ENEMY_AI_STATETREE_OK states=8 ready=1`, `ENEMY_AI_BUILD ALL_OK`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (34/34 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=67.0, Moved=178.2cm, Mutable=True)` & `PASS (6/6 render tests)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 815 game-path refs, 34 catalog refs, 94 python files, 40 listed tests, 101 doc links, 0 problems`; `9/9` selftest caught.

Not checked:
- Hayden live PIE sign-off on combined Branch 2 + Branch 3 (`L_CombatTestRoom`, `L_DungeonGym`, `L_MiniDungeon`); 5–8 s live PIE MP4 capture; 2-client `NM_Client` co-op session; `L_DungeonGym` live NavMesh spawn verification.

Known problems / still broken:
- `FeralRoarSFX` uses the Ash Hound snarl as a `$0` placeholder until real goblin vocal SFX/mocap is added; `ClearLiveArenaEnemies()` leaves prior-round severed gibs/dropped weapons on the Test Room floor (noticed in `11_TestRoom_GoblinPack8.png`, not touched).

Needs from Hayden:
- Live PIE sign-off on `a3/goblin-pack-ai-and-slice` (includes Branch 2 dismemberment/looting + Branch 3 8-goblin pack), Rule-5 commits (`03fc5ad`, `c8b0fc8`, `b274ac9`), and 3 design calls (fleeing catchable vs room auto-clear, disarmed non-goblin melee behavior, procedural dungeon Guardhouse/Deep Crypt goblin swap).

Next step:
- Hayden plays combined A3 Branch 2 + Branch 3 in live PIE (`L_CombatTestRoom` `[B]`, `L_DungeonGym` `[B]`, `L_MiniDungeon`) → sign-off & merge → **A3.5 First real playtest**.

---

## 2026-12-08 — Gemini + Claude (Review) — A3 Branch 2: Live Dismemberment, Physical In-Hand Weapon Drops & Skyrim Corpse Looting   (branch: a3/live-dismemberment-and-drops, commits: c122345..HEAD)

Status: Checked (visual sign-off & `[RULE-5 REVIEW]` test commits await Hayden in live PIE)

Changed:
- `Config/Gore/Goblin.json`, `tools/blender/build_goblin_gore_parts.py`, `tools/ue5_import_goblin_gore.py`, `Content/Art/Characters/Monsters/Goblin_Floor1/Gore/*`, `Content/Art/Materials/M_Ashen_Gore{Flesh,Bone}.uasset`, `Content/Data/AI/DA_Gore_Goblin_Floor1.uasset`, `docs/{DECISIONS,ASSET_SOURCES}.md`: single-source 9-zone Goblin gore config (`Head`, `UpperArm/LowerArm L/R`, `Thigh/Calf L/R`), Blender plane-cut watertight stump caps + rigid/articulated gibs, dark wet arterial flesh & bone materials, dedicated limb-only `PhysicsAsset`s (`BuildGoblinGibPhysicsAsset`, 0 phantom torso bodies), flush `HideBone` joint-pivot stump seating, and simple box collision on droppable enemy weapons.
- `Source/AshenCombat/{Public,Private}/AshenGoreTypes.{h,cpp}`, `AshenLootTypes.{h,cpp}`, `SAshenLootMenuWidget.{h,cpp}`, `AshenEnemyCharacter.{h,cpp}`, `AshenCombatComponent.{h,cpp}`, `AshenCharacter.{h,cpp}`, `AshenHUD.{h,cpp}`, `AshenEnemyVisualProfile.h`, `AshenEditor/AshenEnemy{AI,Anim}Builder.{h,cpp}`: live survivable dismemberment (`Head`=instant kill, `ArmR`=physical weapon drop + `SetDisarmed(true)` + bleed-out, `ArmL`=stagger + bleed, `Leg`=downed bleed-out ragdoll blocking recovery), `SplitMix32` sever hashing, `UpdateKinematicBonesToAnim` pose-matched gibs, replicated `bIsDefeated`/`SeveredZoneMask`/`bWeaponDropped`/`LastSeverEvent` (`OnRep` respawn & silent late-join), `AAshenDroppedWeaponPickup` (FIFO cap `16`), `UAshenLootComponent` (stable `EntryId` atomic co-op looting, never duplicates Ash Shards), `UAshenInventoryComponent` (`COND_OwnerOnly`), Skyrim-style Slate modal menu (`[X]` open/pick up, click take, `[R]` Take All, `[C]` Coin/Cores, `[X]/[Esc]/[Tab]` close), and `[C]` crosshair quick-loot currencies.
- Claude cold-review fixes: Fixed all 3 Blockers (`SplitMix32` uniform RNG, limb-only gib PhysicsAssets with 0 phantom torso bodies, `EntryId` atomic co-op looting) + Should-Fixes 4, 5, 7, 8, 10, 11, 14 + Nits 17–21; deferred data-driven enemy loot tables (SF-9) and multi-client NetDriver harness (SF-6) to Branch 3/Milestone B.
- `[RULE-5 REVIEW]` (`5729598` + review-hardening test commit): new `AshenCombat.Gore.LiveDismembermentWeaponDropAndLoot` (`tools/expected_tests.txt`=32; covers 9-zone validation, explicit bone > Overhead, SplitMix32 distribution, Push exclusion, pose-matched arm gib `< 1.5 cm`, zero phantom pelvis/head bodies + Visibility trace check, disarm/bleed/leg-downed/decapitation, `[X]` weapon pickup, `[C]` quick-loot, stale `EntryId` co-op guard, respawn cleanup) and fail-closed live DX12 PIE shot `10_TestRoom_GoblinDismemberAndLoot.png` in `AshenPIE.CombatTestRoomShowcase`.

Checked (command → result):
- `tools/blender/build_goblin_gore_parts.py` & `tools/ue5_import_goblin_gore.py` → `GOBLIN_GORE_PARTS_OK zones=9`, `GOBLIN_GIB_PHYS_OK` (4/4 limb-only), `GOBLIN_GORE_IMPORT_ALL_OK zones=9`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (32/32 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=82.4, Moved=136.3cm, Mutable=True)` & `PASS (6/6 render tests)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 796 game-path refs, 34 catalog refs, 94 python files, 38 listed tests, 101 doc links, 0 problems`; `9/9` selftest caught.

Not checked:
- Hayden live PIE sign-off of dismemberment feel, dropped cleaver physics, `[X]` Skyrim loot menu, and `[C]` currency quick-loot; real 2-client `NM_Client` co-op session; 5–8 s live PIE MP4 capture; pre-existing Test Room top-left arena banner overlapping legend line 1 (noticed, not touched).

Known problems / still broken:
- Role-based corpse loot items and dropped-weapon labels are still C++ defaults (DataAsset loot table deferred to Branch 3 / Milestone B); `[C]` quick-loot fires before Quick Push when aiming directly at a currency-bearing corpse while not blocking (confirm with Hayden).

Needs from Hayden:
- Parked open while Hayden is away from PC: live PIE sign-off on `a3/live-dismemberment-and-drops` (`L_CombatTestRoom` `[B]`) + Rule-5 test commits (`5729598`, `cca1b8d`) + `[C]` quick-loot vs Quick Push priority near corpses.

Next step:
- In a new chat, branch `a3/goblin-pack-ai-and-slice` (A3 Branch 3) off `a3/live-dismemberment-and-drops` so Branch 2 + Branch 3 can be live-PIE tested together when Hayden is back at his PC.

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
