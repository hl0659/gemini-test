# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-08 — Gemini + Claude (Consult/Review) — A0 Look-Down Fix: 3-Component Mutable Body1P & Removal of HideBoneByName Hack   (branch: a0/mutable-body1p-lookdown, commits: c6c19fc..HEAD)

Status: Checked (pending Hayden live PIE sign-off to close A0; `[RULE-5 REVIEW]` commits `fab380f`, `692e5e5`)

Changed:
- `tools/blender/build_mutable_clip_hulls.py`, `tools/ue5_sync_gear_catalog.py`, `Content/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PUpperBodyMask.uasset`, `Content/Art/Gear/Mutable/CO_Ashen_Hero_Base.uasset`, `docs/ASSET_SOURCES.md`: built 60-tri watertight inverted-U clip hull `SM_ClipHull_1PUpperBodyMask` (hull `z_cut=138.0 cm`, `0` non-manifold edges, `100%` arm/collar clipped & lower kept in Blender Mutable triangle-culling audit) and added 3rd UE 5.9 Mutable component `"Body1P"` (`_B1P` + `Body1P_Mask` tags, `Chest`/`Legs`/`Feet`/`Waist`) to `CO_Ashen_Hero_Base` (`RootComp Linked=3`).
- `Source/AshenEditor/Private/AshenMutableBuilder.cpp`, `Source/AshenCombat/{Public,Private}/AshenEquipmentComponent.{h,cpp}`, `Source/AshenCombat/{Public,Private}/AshenCharacter.{h,cpp}`, `docs/DECISIONS.md`: added owner-only `FirstPersonBodyMesh` (`LeaderPose` follower of `GetMesh()`, `SetDisablePostProcessBlueprint(true)`, lazy local-owner Mutable binding + async-swap LeaderPose re-sync watcher + NullRHI fallback slots & `SetBodyFallbackOwnerNoSee`), deleted `HideBoneByName("head"/"upperarm_l"/"upperarm_r")` and `-7 cm` body shift on `GetMesh()` (keeping `OwnerNoSee(true)` + `bCastHiddenShadow=true` + `AlwaysTickPoseAndRefreshBones` in local 1P -> restores full armed world shadow, removes hollow collar & collapsed shoulder blobs), and set `LookDownEyeOffsetCm=(28, 0, 2)`, `LookDownFullPitchDeg=58°`, and `LookDownMinPitchDeg=-80°` (all local-1P overrides restored on external view / unpossess per Claude review `S3`).
- `[RULE-5 REVIEW]` (`fab380f` + review-hardening commit): updated `AshenCombatTests.cpp` Split-Rig/Equipment tests for 3-component `Body1P`, S4/S5 fallback sync, and external-view `ViewPitchMin`/anim-tick restoration (`S3`); extended `AshenPIE.MutableArms1PVerification` to audit armored (`Z <= 152.5 cm`, `max_z=151.2`) & bare (`Z <= 142.0 cm`, `max_z=140.8`) `Body1P` (`S1`, `0/0` leaks + LeaderPose sync), `AshenPIE.VisualHarnessTier1` to measure 1P clearance against `FirstPersonBodyMesh`, and `AshenPIE.CombatTestRoomShowcase` with bright `-60°`/`-80°` look-down shots (`12_`/`13_TestRoom_LookDown*_Body1P.png`) + true open-edge boundary rim screen-projection gate across chest + both armholes (`S2`, `442` open-edge verts, `on_screen=0`).

Checked (command → result):
- `tools/blender/build_mutable_clip_hulls.py --only SM_ClipHull_1PUpperBodyMask` & `tools/ue5_sync_gear_catalog.py --mutable-only` → `CLIP_HULL SM_ClipHull_1PUpperBodyMask: tris=60 non_manifold_edges=0 z_cut=138.0`; `MUTABLE_BUILD_RESULT: state=2 compiled=1 saved=1`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (34/34 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=77.9, Moved=143.0cm, Mutable=True)` & `PASS (6/6 render tests)` (`Body1P` armored `16,722` verts `max_z=151.2` `0/0` leaks, bare `15,425` verts `max_z=140.8` `0/0` leaks; `-60°`/`-80°` true open-edge rim `442` verts `on_screen=0`; `VisualHarness` clearance `35.84/35.70/37.94 cm`, `inside_mesh_rays=0/0/0`).
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 838 game-path refs, 34 catalog refs, 94 python files, 40 listed tests, 101 doc links, 0 problems`; `9/9` selftest caught.

Not checked:
- Hayden live PIE sign-off of look-down feel (`LookDownEyeOffsetCm=(28,0,2)`, `LookDownFullPitchDeg=58°`, `LookDownMinPitchDeg=-80°`), 3P Kick sync, and bare-body `[K]` toggle; crouch/sprint look-down framing; multi-client `NM_Client` co-op; 5–8 s PIE MP4.

Known problems / still broken:
- `FirstPersonBodyMesh` stays empty for the ~10-frame initial Mutable compile on level load (deliberate to avoid flashing unclipped head/arms before `"Body1P"` arrives); `LookDownMinPitchDeg=-80°` clamps straight-down pitch at `-80°` rather than `-89°`.

Needs from Hayden:
- Live PIE check of look-down (armored + `[K]` bare + `[Q]` Kick) + sign-off on camera feel (`LookDownEyeOffsetCm=(28,0,2)`, `LookDownFullPitchDeg=58°`, `LookDownMinPitchDeg=-80°`) and `[RULE-5 REVIEW]` test commits to close **A0**.

Next step:
- Merge `a0/mutable-body1p-lookdown` after Hayden's PIE sign-off, tick off **A0** (and **A3.5**), and begin **A4 — Floor 1 roster v1**.

---

## 2026-12-08 — Gemini + Claude (Review) — A3 Branch 3: Nocturnal Goblin Pack AI, Choke-Point Ambushes, LOS Room Alerts, Active Prowling & Radial Push   (branch: a3/goblin-pack-ai-and-slice, commits: b94b90f..HEAD)

Status: Hayden-approved (live PIE sign-off 2026-12-08; `[RULE-5 REVIEW]` commits `03fc5ad`/`c8b0fc8`/`b274ac9`/`2594d54`/`d2fcbfb`/`8cc6dd3`/`d21ff47`/`a08293b`/`939df6f`/`cddb40d`/`8875fad`/`4471a27`/`b8fade9` approved; merged to `main`)

Changed:
- `Source/AshenCombat/{Public,Private}/AshenCombatDirectorSubsystem.{h,cpp}`, `AshenAIController.{h,cpp}`, `AshenEnemyStateTree.{h,cpp}`, `AshenEnemyCharacter.{h,cpp}`, `AshenCombatComponent.{h,cpp}`, `AshenAudioSubsystem.{h,cpp}`, `AshenEnemyArchetype.h`, `AshenEnemyVisualProfile.h`, `AshenLootTypes.{h,cpp}`, `AshenCharacter.{h,cpp}`, `SAshenLootMenuWidget.cpp`, `AshenHUD.cpp`, `AshenTestRoomGameMode.{h,cpp}`, `AshenGameMode.{h,cpp}`, `AshenWorld/AshenDungeon{Builder,LayoutGenerator}.{h,cpp}`, `Config/DefaultGame.ini`, `docs/DECISIONS.md`: fixed all 4 mid-fight Goblin stall causes; tuned `DA_Archetype_GoblinSwarmer` (`455/690 cm/s`, `Aggression=0.92`, `0` block); added per-squad co-op Director cap (`2` solo / `3` duo), `0.80 s` `FAshenST_FeralRoar`, sole-source `UAshenLootTableDataAsset`s with auto-collected Monster Cores on kill, partial Goblin physical drop odds (~55% lootable / ~45% empty), and replicated corpse ash-dissolve (Hayden confirmed working in live PIE), designer-tunable radial Block-Push/Kick shove (`940 cm/s` + `175` lift + `MaxCleave=8`), `[Z]` quick-loot currencies (`[C]` pure Quick-Push), Test Room HUD `Y=226` + gib/drop sweep, pure Floor 1 Goblin `L_MiniDungeon` (`3/5/4/6/7/8/12/12`), ZERO mid-room pop-in spawns, HUD world-geometry LOS occlusion, organic 2–3 huddle room spawns (`135 cm` wall clearance), 9-way coprime-dealt grounded pre-aggro ambient pose pool + role-split doorway-flanker (`A_Goblin_Ambient_Crouch`/`Thief`) vs room-alert (`Guard_Loop`/`Dagger`/`Thief`/`LookAround`/`Crouch`) ambush stances (zero `A_Goblin_Groggy_Loop` on-all-fours idle/ambush) with NavMesh doorway-cheek validation, world-geometry-only `HasLineOfSightTo` + full-room LOS `AlertAggro`, and smooth `WalkSpeed` continuous prowling + mid-brawl wait-ring feral taunts.
- `tools/ue5_retarget_goblin_anims.py`, `tools/ue5_build_dungeon_gym.py`, `tools/ue5_build_enemy_ai_assets.py`, `Source/AshenEditor/AshenEnemy{AI,Anim}Builder.{h,cpp}`, `Config/Animation/Goblin_MontageTimings.json`, `Content/Art/Animations/Goblin/*`, `Content/Data/AI/*`, `Content/Maps/L_DungeonGym.umap`: retargeted 7 combat/loco clips + 8 grounded ambient clips (`A_Goblin_Ambient_{Crouch,Dagger,Hunched,LookAround,Looter,Rest,StandBreak,Thief}` from owned `JohnAshenSpire`, `MonsterAnims`, and `Free_Idle_Animation_Pack_anim`, `$0` spend); stabilized `A_Goblin_Idle` head gaze (`58.8°/91.4°` -> `1.9°/3.3°`); scoped `clavicle_r`/`clavicle_l` arm-only blend strictly to `ABP_Ashen_Goblin`; cleared `L_DungeonGym.umap` `default_game_mode` override to `None`; rebuilt `DA_LootTable_Goblin_Floor1.uasset` with partial physical drop odds.
- Claude cold-review fixes across 4 review passes (`cf5613a`, `9120818`, `c8b0fc8`, `b274ac9`, `832af86`, `d2fcbfb`, `a7f56fd`, `d21ff47`, `1d08f76`, `939df6f`): fixed Blocker `B1` (`LineTraceSingleByObjectType(WorldStatic|WorldDynamic)` + wall-behind-goblin test) and `S1`–`S6`.
- `[RULE-5 REVIEW]` (`03fc5ad`, `c8b0fc8`, `b274ac9` approved; `2594d54`, `d2fcbfb`, `8cc6dd3`, `d21ff47`, `a08293b`, `939df6f`, `cddb40d`, `8875fad`, `4471a27` new + `SEATED_FLOOR_CLIPS` audit bucket in `tools/ue5_retarget_goblin_anims.py`): `ST_Ashen_HumanoidCombat` `6 -> 8`; `GoblinPackMoraleRoarStallAndLoot`, `LiveDismembermentWeaponDropAndLoot`, and `GoblinPackRoomsAndReinforcements` (`tools/expected_tests.txt`=34).

Checked (command → result):
- `tools/ue5_retarget_goblin_anims.py` (`ASHEN_GOBLIN_AMBIENT_AUDIT_ONLY=1`) → `GOBLIN_AMBIENT_AUDIT_OK clips=8` (`Rest` pelvis=9.8/head=53.2/foot=0.5 cm, `Crouch` pelvis=33.9/head=76.4/foot=3.4 cm, 6 upright clips pelvis=70.9..73.4 cm).
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (34/34 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=84.0, Moved=132.8cm, Mutable=True)` & `PASS (6/6 render tests)`.
- `python tools/check_repo.py` & `test_check_repo.py` → `[CHECK_REPO] OK - 836 game-path refs, 34 catalog refs, 94 python files, 40 listed tests, 101 doc links, 0 problems`; `9/9` selftest caught.

Not checked:
- Claude cold-review on solo-session fast-track polish commits `1cd2409`..`b8fade9` (Hayden approved direct merge per AGENTS.md Cross-review rule 8); 5–8 s PIE MP4; 2-client co-op.

Known problems / still broken:
- `FeralRoarSFX` uses Ash Hound snarl as a `$0` placeholder; `A_Goblin_LegCrawl` is saved on disk as a preview clip only (`pose_min_z=55.2 cm`); a goblin that flees into and joins another room's squad still counts toward its original room's clear tally; wall-burrow/hole reinforcement spawners are deferred to future Goblin Hive dungeons.

Needs from Hayden:
- Nothing — A3 (Branches 1–3) signed off and merged to `main`.

Next step:
- **A3.5 — First real playtest (goblin slice)** in `L_MiniDungeon` / `L_DungeonGym` → fun yes/no + notes, then **A4 — Floor 1 roster v1**.

---

## 2026-12-08 — Gemini + Claude (Review) — A3 Branch 2: Live Dismemberment, Physical In-Hand Weapon Drops & Skyrim Corpse Looting   (branch: a3/live-dismemberment-and-drops, commits: c122345..HEAD)

Status: Hayden-approved (live PIE sign-off & `[RULE-5 REVIEW]` commits `5729598`/`cca1b8d` approved 2026-12-08; merged to `main` via `a3/goblin-pack-ai-and-slice`)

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
- Nothing — signed off and merged to `main` via `a3/goblin-pack-ai-and-slice`.

Next step:
- In a new chat, branch `a3/goblin-pack-ai-and-slice` (A3 Branch 3) off `a3/live-dismemberment-and-drops` so Branch 2 + Branch 3 can be live-PIE tested together when Hayden is back at his PC.
