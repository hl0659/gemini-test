## 2026-12-15 — Builder (Claude) — Review Build #2 failure diagnosis   (branch: diag/rb2-review-build-2, docs only)

Status: Unverified. This is a read-only diagnosis: code at `origin/dev` b9fde40 and the packaged-session log. No Unreal launch.
Log = `E:\AshenReview\Current\AshenSpire\Saved\Logs\AshenSpire.log` (Hayden's session, 04:29–04:47 UTC). Station numbers are
from the shipped manifest: 1 goblin_loco, 2 goblin_pack, 6 swings_1p (duelist), 9 mini_dungeon.

### Q1. Goblins and the duelist never move in L_CombatTestRoom. Most likely: no usable navmesh in the cooked map.
- Every L_CombatTestRoom load logs `LogNavigation: Warning: Recreating dtNavMesh instance (RecastNavMesh-Default) due mismatch in number
  of bytes required to store serialized maxTiles (serialized: 27, 5 bits) vs calculated required (3, 2 bits)` (log:1167, 1271, 1326,
  1496, 1534, 1590, 1638). It appears on no other map: hub, L_DungeonGym and L_MiniDungeon (log:1672–1697) are clean, and their enemies move.
  The warning was seen and left in `docs/devlog/build-review-package.md:39` (on dev).
- The test-room tiles were baked by a commandlet: `AshenEnemyAIBuilder.cpp:937-941` (EditorMode init, then `Build()`), called from
  `tools/ue5_build_combat_test_room.py:392`. The mini dungeon only places a volume (`tools/create_mini_dungeon_map.py:13-30`) and builds at
  runtime (`DefaultEngine.ini:7` `RuntimeGeneration=Dynamic`). After a successful load the engine skips the first rebuild unless
  `bForceRebuildOnLoad` is set (`Engine/.../NavigationData.h:571-574`). So the recreated navmesh, which dropped its tiles, most likely stays empty.
- `AAshenAIController::MoveTowardLocation` takes the direct-steer fallback only when there is no nav data at all (`AshenAIController.cpp:663,727-746`).
  A crowd `MoveToLocation(...)` that returns anything other than Failed counts as success. It is re-requested every 0.5 s and never
  checked for progress (`:689-699`). An agent off the navmesh therefore sits "Moving" at 0 cm/s.
- Ruled out:
  - AI freeze: only lookdev stations call it, per world (`AshenReviewSubsystem.cpp:278`, `AshenLookDevRig.cpp:1717-1742`), and stations 1 and 2 ran first (log:1151-1345).
  - Config JSON: `Config/Animation/*.json` is read only by editor builders (`AshenEnemyAnimBuilder.cpp:235,287`, `AshenEnemyAIBuilder.cpp:165`).
    The runtime reads only LookDev and Review (`AshenLookDevRig.cpp:1192`, `AshenReviewManifest.cpp:242`).
  - StateTree and archetype cooking: both are in `Manifest_UFSFiles_Win64.txt`, a load miss fails loudly (`AshenAIController.cpp:84-95`, `AshenTestRoomGameMode.cpp:198-203`), and the log has 0 such lines.
  - Possession: `AutoPossessAI=PlacedInWorldOrSpawned` (`AshenEnemyCharacter.cpp:115-116`).
  - Speed: MaxWalkSpeed comes from `Arch->ChaseSpeed` (`:439`, `:671-676`), and the same archetype moves in L_MiniDungeon.
  - Play-rate change: `AshenEnemyAnimInstance.cpp:56-68` only scales the clip.
- Smallest fix: `[/Script/NavigationSystem.RecastNavMesh] bForceRebuildOnLoad=True` in `Config/DefaultEngine.ini`. Better: stop baking
  tiles in the commandlet (`AshenEnemyAIBuilder` hotspot, plus a rebuild of `L_CombatTestRoom.umap`, which needs an lfs lock). Also log or count a stall in
  `MoveTowardLocation` (crowd move "ok" but under 5 cm of travel in 1 s) so this can't hide again. **Needs an Unreal run** (re-cook, packaged probe).

### Q2. Why the launch check passed
- It measured `[ReviewHub] READY` plus `0 problem(s)` plus 0 `Error:` lines (`docs/REVIEW_BUILD.md:53-58`, `docs/devlog/build-review-hub.md:34-35`). READY is
  logged in the same tick that the spawner returns true (`AshenReviewSubsystem.cpp:216-227`, `:300-305`), before any AI tick. The nav warning is a `Warning:`.
- Telemetry that already exists: `FAshenAIBrainTelemetry` CrowdMoveRequests, MoveRecoveryFallbacks and DirectMoveFallbackTicks
  (`AshenAIController.h:139-141`, read through `GetBrainTelemetry()` `:199`); `IsBrainRunning()` `:208`; `FAshenAICombatContext` Target, DistanceCm,
  ActiveTask and SlotKind (struct at `:36`, ActiveTask `:113`). `pie_telemetry.json` (`AshenWorldTests.cpp:1464`) has no enemy-motion fields
  (only visual validity, `:1431-1443`), and it runs in editor PIE, which never sees cooked nav.
- Probe to add (AshenWorld review hub, `-ReviewProbe`): 10 s after READY, per enemy, report spawn→now 2D displacement, peak
  `GetVelocity().Size2D()`, ActiveTask, IsBrainRunning, DistanceCm and the 3 counters. Also report `ProjectPointToNavigation` at the 4 builder verify points.
  Fail if any enemy with a target farther than melee reach moved less than 100 cm, or a verify point is off-nav. Write JSON next to the shot.

### Q3. Mini-dungeon goblins pitch face-down. Most likely the clip pose, not C++ (not confirmed).
- Every C++ rotation writer is yaw-only:
  - `AshenAIController.cpp:771-773`
  - warp target `AshenEnemyCharacter.cpp:305-309` (yaw-only, Z = own Z)
  - SkewWarp `bIgnoreZAxis`, Facing (`AshenEnemyAnimBuilder.cpp:375-378`)
  - `bUseControllerRotationPitch=false` (`AshenEnemyCharacter.cpp:57`)
- Root-motion gap-closers: Thrust, ShivStab, DashAttack, LeapAttack and BeastPounce (`tools/ue5_retarget_goblin_anims.py:111-137`, baked `:942-951`).
  Local QA files (Dec 8–9, older than dev, not regenerated):
  - `Saved/QA/Goblin/goblin_retarget_report.json` DashAttack: pelvis min Z 37.4 cm, head 51.2 cm, head_fwd 38.4 cm (head near the floor).
  - `Saved/QA/VT2/goblin_spin_audit.json` DashAttack: yaw swing 141°; LeapAttack: 111.6°.
  - `goblin_dash_probe.json`: root bone rest `root_rot [90,0,0]`. The bake assumes MetaHuman axes (`AshenEnemyAnimBuilder.cpp:1522-1524`).
- Confirm with one PIE capture that logs actor pitch and head-bone Z per frame over those 5 montages. If the actor pitch is nonzero, clamp it to yaw-only after
  root motion (`AshenEnemyCharacter`, hotspot). If the pitch is 0 and the head is low, it is the clip: drop or re-author DashAttack and LeapAttack for goblins (archetype
  attack data plus clips; Tychus). **Needs an Unreal run.**

### Q4. Blocked goblins stand in a row, square-on, idle. Most likely: slots with no nav check plus partial paths.
- Slots are pure ring geometry around the target, with no nav or wall test (`AshenCombatDirectorSubsystem.cpp:690-755`, overflow `:757-771`).
  MoveToSlot heads for the slot (`AshenEnemyStateTree.cpp:1370-1377`). `MoveTowardLocation` projects each goal within 220 cm (`AshenAIController.cpp:671-685`),
  so in a corridor many slots collapse onto one strip, which gives the row. `MoveToLocation(..., bAllowPartialPath=true)` (`:693`) walks to the nearest
  reachable point and stops, and nothing checks for a partial path or "target unreachable" (0 grep hits). `FaceActorSmoothly` every tick (`StateTree:1366`) keeps them square-on.
  Goblins have wide orbit off by design (`:1384-1386`).
- Reuse (no EQS in the repo):
  - the candidate scorer with nav projection and LOS trace, `FindBestSightlineVantage` (`StateTree:273-345`)
  - tangent prowl with StrafeSign (`:1419-1470`)
  - Director `RequestSlot` and Wait promotion (`Director:811-911`), `GetSlotWorldLocation` (`:929`), `TryClaimWaitTaunt`.
- Smallest fix: in `GetSlotWorldLocation`, nav-project each slot and skip slots that fail or have no nav raycast from the target. In MoveToSlot, if the
  path is partial, pick a reachable vantage with the existing scorer and prowl there. Files: Director and StateTree (not hotspots). **Needs an Unreal run** (L_MiniDungeon).

### Q5. Sounds
- (a) **Confirmed in code.** `bHasMetalArmor = bShowHelm` (`AshenEnemyVisualsComponent.cpp:333-337`). `bShowHelm` defaults to true (`AshenEnemyArchetype.h:419`),
  and `DA_Archetype_Frontliner` does not override it (no `bShowHelm` in its strings). `IsMetalArmorHit` returns `bHasMetalArmor` for any bone
  (`AshenCombatComponent.cpp:1175-1186`), so every hit routes to HitArmor (`:1538-1540`), although the rival wears a gambeson (`VisualsComponent:318-326`).
  HitBoneName is often None too (log:1728, 1731, 1751). Fix: derive armor from the loadout chest (false for gambeson) and keep the helm for head and neck only. Add a logic test.
- (b) **Confirmed.** The player's fireball (`UAshenGA_Fireball`, `AshenGameplayAbility.cpp:799,804`) uses skill data `SFX_Cast=SFX_Dodge_Whoosh`,
  `SFX_Impact=SFX_Posture_Break` (`AshenSkillDataAsset.cpp:122-123`). fix/combat-sfx changed only the archetype `CastSFX`/`ImpactSFX`
  (`AshenEnemyArchetype.h:383-389`, used at `AshenEnemyCharacter.cpp:977-999`). Fix: point the skill at the same two assets (one source).
- (c) Most likely (not measured). There is no low-pass anywhere: `SA_Combat_3D` carries only falloff and non-spatialized radius, and the MetaSound specs have no filter
  (`AshenPillar2AssetBuilder.cpp:922-930`). The only player foley is `MS_Ashen_FootstepStone` (`AshenCharacter.cpp:214`): walk volume 0.36, pitch 0.90–1.04,
  landing pitch 0.80–0.88 (`AshenFirstPersonRigComponent.cpp:272,309`), gain 0.85 (`AshenPillar2AssetBuilder.cpp:1477`). **No armor or gear foley exists.**
  The footstep WAVs never went through the VT2 pack (`tools/build_vt2_sfx_pack.py` has no footstep), so they sound dull next to the brightened hits.
  Fix: run the same band-energy gate on the footsteps, then rebuild or replace them (Tychus, then Hayden's ear). Armor foley is new content and needs Hayden.
- (d) **Confirmed.** A goblin's only voice is `FeralRoarSFX` (`VP_Ashen_Goblin_Floor1` → `SC_Ashen_Fab_GoblinRoar`). It plays on aggro, on a 4.5 s wait taunt per squad, and on
  panic or regroup (`StateTree:1455,1092,1263`). Windup, swing and impact vocals exist only on the legacy-monster path (`AshenEnemyCharacter.cpp:1182-1234`),
  and only hound, troll and guardian set them (`AshenEnemyVisualsComponent.cpp:913-950`). Barks are human-only (`StateTree:174`). There is no hurt vocal and no enemy footstep code;
  the new clips carry `Foot_L/R_Down` sync markers but no sound notify. Fix: add attack, hurt and footstep slots on `UAshenEnemyVisualProfile`, fired from the AnimBP
  phase path (`AshenEnemyCharacter`, hotspot) and the foot markers (`AshenEnemyAnimBuilder`, hotspot). The vocal assets need Hayden.

### Q6. Do the new goblin clips play? Yes by reference (playback not seen).
- 4813b1c replaced the 17 clips in place. In the dev blob, `BS_Goblin_CombatLocomotion` names all 17 paths, and `ABP_Ashen_Goblin` names the BS and `A_Goblin_Idle`. All are in
  `Manifest_UFSFiles_Win64.txt` (cooked 04:13). In stations 1 and 2 the goblins never moved (Q1), so only the forward idle was visible.

### Proposed fix workers, in order (U = needs the Unreal slot)
1. U · nav: `bForceRebuildOnLoad` or a test-room nav rebuild, plus the MoveTowardLocation stall counter. Touches Config, AIController and, if rebuilt, AIBuilder (hotspot) and the umap lock.
2. U · review probe (Q2) in AshenReviewSubsystem, then re-run the launch check on stations 1, 2, 6, 7 and 9. This gates every later visual branch.
3. U (logic test) · Q5a armor flag plus Q5b fireball SFX. Small, separate commits; not hotspots.
4. U · Q4 slot nav-validation and partial-path vantage (Director, StateTree) in L_MiniDungeon with the probe from 2.
5. U · Q3 pitch capture, then a clamp (AshenEnemyCharacter, hotspot) or a clip change (Tychus).
6. U · Q5d goblin vocals and footsteps (AshenEnemyCharacter and AnimBuilder hotspots; serialize after 5). Assets need Hayden.
7. No U · Q5c footstep band measurement (offline tool); rebuild after Tychus.

Not checked:
- Anything in a running game (no Unreal). The engine's navmesh recreate and rebuild path is inferred from the log and public headers; engine source is not installed.
- Footstep spectrum: the WAV payloads in the `.uasset` files are not plain PCM, and my extraction failed.
- Q3 QA JSONs predate dev.

Needs from Hayden: nothing now. Later: armor foley and goblin vocal assets (new content).
