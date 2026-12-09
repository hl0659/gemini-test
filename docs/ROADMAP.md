# Ashen Spire — Ground-Truth Roadmap

> **Current Focus:** Milestone A — "Ten Minutes of Real Combat" (UE 5.9, co-op-ready), cut down 2026-12-06 to one
> arming sword, first person only. Hayden's scope and design calls: `docs/DECISIONS.md`.
> **What "done" means depends on the system:** simulation must *work* (checks), combat & progression must be *fun*
> (Hayden plays), terrain must *look natural* (Hayden vs. references), dungeons must *flow* (metrics, then Hayden).
> **Visual gate:** Hayden's eyes in live PIE. Automated tests prove logic only. Hayden should never have to load UE
> just to find that a known problem is still there — builds go to Hayden only with a short "try this / known broken" note.

---

## Decisions
All of Hayden's scope and design calls live in `docs/DECISIONS.md` (Milestone A scope, base warrior kit, co-op,
non-commercial, asset routes, enemy variety baseline, VT2 1P framing).

## Work lanes
- **Collaborative hub (Gemini + Claude via `tools/peer_claude.ps1` + `CLAUDE.md`):** Both agents operate as peer engineers
  under one control hub, consulting on design/pitfalls before coding and alternating Builder/Reviewer per task. Both can
  access the local repo, Blender, and UE/PIE workflows on Hayden's machine; cloud-only sessions remain git/design/C++ only.

---

## What Genuinely Works Today (Checked in UE 5.9)
- **Combat logic (`AshenCombat`):** branching combo graph (`UWeaponDataAsset`), parry/clash/block/riposte, directional
  dodge, swept blade traces, 4-slot GAS skills + cooldowns, knockdown ragdoll, Chaos crates. Hayden: player attacks
  "felt good".
- **Dungeon loop logic (`AshenWorld`):** room-tile stitcher (`FAshenDungeonLayoutGenerator`), camp bedroll rest, death
  rollback + Fragmented Soul recovery, Crystal Threshold transit, Floor 1 look-dev rig.
- **UE 5.9 foundation:** Mutable + MetaHuman + ChaosCloth, `L_DungeonGym`, `MHC_JohnAshenSpire_Body/Head` with 69
  retargeted clips. Existing monster meshes: Ash Hound, Highland Troll, Vault Guardian (`/Game/Art/Characters/Monsters/`).
- **Pipelines:** sole socket writer (`socket_contract.json`), data-driven gear (`GearCatalog.json` → Mutable).
- **Not good:** no dismemberment worth keeping (rebuilt in A3), goblin/creature AI not built yet (A3/A4), no replication code yet.

---

## Process
- [x] Adopt `AGENTS.md` v2.2 (Hayden-approved 2026-12-06; old `.agents/rules/*` retired, kept in git history).
- [x] Infra #1: `tools/check_repo.py` + self-test + GitHub Actions `repo-checks` (Checked: CI run 47596332761 green);
      central `UE5_ROOT` / `BLENDER_EXE` via `tools/AshenEnv.ps1` / `tools/ashen_paths.py`.
- [x] Infra #2: `run_checks.ps1` Logic (`-Logic`, `-NullRHI`, `tools/expected_tests.txt`, 25/25 exact names) vs Render (`-Render`, real DX12 PIE, `tools/expected_render_tests.txt`, 3/3 exact names incl. `VisualHarnessTier1` + shared PIE telemetry) split + fail-closed self-test (`tools/test_run_checks.ps1`) + `check_repo.py` dual-manifest enforcement; `tools/run_pie_verify.ps1` retired (Hayden-approved & merged 2026-12-07). Also merged: Tier 1 Visual Harness (`tools/visual_harness.py`, pure-numpy SSIM; follow-up: add well-lit test room presets).
- [x] PIE FPS trend (Checked 2026-12-06 on `main @ 790961a`): no vsync/`t.MaxFPS` cap (`bUseVSync=False`,
      `FrameRateLimit=0`). Standalone 1080p `L_DungeonGym` (`profile_insights.py`, 3s warmup, 1,849 steady frames):
      `avg=7.612 ms (131.4 FPS), med=7.535 ms, p95=8.891 ms` (PASS; faster than prior `124.1 FPS`). Top 5 steady GPU:
      ShadowDepths/VSM `1.45 ms`, Lumen DiffuseIndirectAndAO `1.38 ms`, VRS/CAS `1.16 ms`, Post/TSR `1.07 ms`,
      Nanite::DrawGeometry `0.78 ms` (`UWorld_Tick` GT `2.89 ms`). PIE smoke trace median is `8.36 ms` (~120 FPS); the
      `48–54 FPS` smoke avg (`p95=51.55 ms`) comes from averaging 5 `FScreenshotRequest` stalls + 2 Mutable swaps into
      its 115-tick sample window (`AshenWorldTests.cpp:678-820`).
- [x] Infra #3: Git LFS configured going-forward only (`.gitattributes` for `*.uasset`, `*.umap`, `*.fbx`, `*.blend`, `*.glb`, `*.obj`, `*.psd`, `*.spp`, `*.png`, `*.jpg`/`*.jpeg`, `*.tga`, `*.tif`/`*.tiff`, `*.exr`, `*.hdr`, `*.dds`, `*.wav`, `*.ogg`, `*.mp3`, `*.mp4`, `*.mov`; `git lfs install --local`; `lockable` intentionally omitted so UE/builders never hit read-only saves, while `git lfs lock <path>` works on demand; CI keeps `lfs: false` so GitHub Actions uses 0 LFS bandwidth; Hayden-approved 2026-12-08).

## Milestone A — Ten Minutes of Real Combat (ACTIVE)
Goal: Hayden plays ~10 minutes in one dungeon, first person, with a one-handed arming sword + kick + battle surge
against varied, smart enemies that come apart when hit — and wants to play again. First real playtest: the goblin
slice (A3.5).
- [ ] **A0 — Sword grip & readability:** arming sword mesh (Forma-Pipe, hard surface) on `weapon_r_socket`; grip posed
      by eye in Blender around the real sword mesh, layered onto the finger bones; socket placed by eye in the posed
      hand; `GetFingerCurlProfile` curl table deleted (plan: `docs/DECISIONS.md` "The grip fix"). Free off-hand:
      loose fist near the chest in guard, out of frame during swings. Live PIE sign-off.
      Already Checked and kept: forearm twist under Mutable, `A_John_Combat_*` wiring + root-lock, grip measurement,
      1P view layer (`FAshen1PGuardPose`; its number tuning is past the two-attempt cap, A1.5 replaces it in 1P),
      Blender arming-sword grip/poses + look-down eye blend (`claude/scope-cut-milestone-a`, merged via `claude/remove-shield`;
      flagged commits `5d97419` and `07c20f4` Hayden-approved 2026-12-06; live PIE sign-off batched after Battle Surge).
      Parked with the shield: shield grip, the shield 1 cm self-test failure (-0.8 mm baseline).
      **Known bug (Hayden PIE 2026-12-06):** looking down with weapons drawn puts the camera inside the gambeson
      collar/chest. Fix in the 1P view layer: camera near-clip/forward offset or local-viewer-only collar/neck
      hiding; add a "look down 60°" shot preset + a check that the camera is outside the body (approved clearance
      threshold: `>= 2 cm`).
      **Known bug (Hayden PIE 2026-12-07):** looking down 60°+ leaves John's persistent full-body arms sticking
      straight forward horizontally (needs AimOffset / camera-pitch follow later).
- [x] **A1 — AI instrumentation + honest attack timing (pure C++, cloud lane writes / PC lane builds):** *(Hayden-approved 2026-12-06 as "a good step in the right direction… pretty good for now". Follow-up for A2: the spark/glint
      tell may be too easy once real attack anims carry the tell; revisit then. Checked on PC @ ba87501 incl. review fixes 5efb338:
      `tools/run_checks.ps1` → `[TESTS] PASS (22/22)`, per Gemini's A1 review (git history); clip-timestamp timing deferred to A2)* telemetry;
      single windup scaling with a readable minimum; strike no longer re-aims every frame; human-like reaction delays;
      per-archetype poise / flinch budget on `UAshenCombatComponent` (fixes light-spam stunlock — Hayden: knight duels
      "way too easy"); hit traces return the real bone
      (capsule currently eats the hit → `BoneName == None`). *(Current `UAshenAnimInstance` has no montages/notifies/root
      motion, so montage work and per-clip timestamp timing wait for A2.)*
- [x] **A1.5 — First-person combat set + base warrior kit:** *(Hayden-approved 2026-12-08 in live PIE on `a16/remove-legacy-dismemberment`: "Sparks are fixed! The +35% feels pretty good, sasuke push is good... this is the best it has ever looked"; ready to begin **A2**)* a 1P set authored for the camera (VT2 clarity; replaces
      the hip-level Mixamo clips + IK in first person): guard idle, light combo, heavy, block, push, kick. Both agents
      try different authoring avenues, render footage, and visually critique motion quality before presenting to Hayden
      in PIE (`docs/DECISIONS.md` "Animation strategy"). Mocap stays for third person (enemy knights, player 3P).
      Kick = posture-breaking boot (Q); battle surge = meter from clean hits/blocks/parries (~8 to fill → 6 s of +25%
      attack speed and no flinching, E), any one-handed weapon.
      Done so far (`claude/remove-shield`, Checked + Gemini cold-reviewed): shield + Shield Charge removed; combo graph
      = VT2 Sword moveset (H1 heavy sweep, Push from the guard, Push-Attack stab); Kick on Q (`UAshenGA_Kick`, no kick
      clip yet). Battle Surge on E (`gemini/a15-battle-surge`, Checked): server-authoritative replicated meter + 6 s
      +25% melee speed + no flinching + HUD meter/countdown + `AshenCombat.Skills.BattleSurge` test. Remaining for
      A1.5: 1P combat animation set (guard, light, heavy, block, push, kick) via dual-agent render & critique.
      Updated 2026-12-07 on `a15/1p-motion-pass` (Checked; Hayden PIE found L1 wrist snap/off-screen recovery & stiff
      look-down arms, Kick movement functional but robotic): Hayden committed to **Split-Rig** (`Arms1P` on camera +
      UE 5.9 `FirstPerson` rendering + arm/head-hidden 3P look-down body + 3P Kick leg) and opened a **$25 Fab budget**
      (evaluating free + paid packs alongside GEM-X). Branch 1 (`a16/mutable-arms1p`, Checked): two-component Mutable
      `CO_Ashen_Hero_Base` (`Body` + `Arms1P`, `0/0/0` leaks armored & bare). Branch 2 (`a16/split-rig`, Checked):
      camera-attached `FirstPersonArmsMesh` + `FirstPersonWeaponMeshComp` (`FirstPerson` FOV `84°` / scale `0.45`),
      deleted runtime arm IK/spine-pitch (`FAshen1PViewLayerState`), gated 3P `upperarm_l/r`+`head` hiding & split-head
      `OwnerNoSee` strictly on `IsLocalFirstPersonViewer()` (uncontrolled NullRHI pawn stays unhidden, look-down clearance
      `20.81/21.09/22.85 cm`, `inside_mesh_rays=0`), exported `L1.SwingPath` via `tools/ue5_export_1p_swing_path.py`, and
      phase-locked `Arms1P` combo playback (`l1_live_sweep_align_max_deg <= 6.0°`, socket-space). Branch 3
      (`a15/fab-1p-and-testroom`, Checked 2026-12-07): retargeted Exouch 1P Sword onto `Arms1P` for all 8 Arming Sword
      nodes (`L1–L3`, `H1–H3`, Block-based `Push`, `PushAttack`) + `GuardIdle` + `Block`/`ParrySnap`/`BlockHit_01/02`,
      swapped 1P Kick to Motifect `front_kick.fbx`, exported all 8 `SwingPath`s (`l1_live_sweep_align_max_deg=2.03°`, S2
      active sway cut enabled), wired `cplomedia` SFX + CGHOW `NS_Sparks08` + floor-projected Vefects blood splat, and
      built well-lit `/Game/Maps/L_CombatTestRoom` (`AAshenTrainingDummy` Strike + 240 cm Parry Sparring stations). Branch 4
      (`a16/combat-foundations-and-kruber-1p`, Checked 2026-12-08): adopted Hayden's Real UE5 Foundations Standard
      (`UAshenAudioSubsystem` + SoundMix/Attenuation/Concurrency + 14 curated `cplomedia` SoundCues + `DA_CombatAudioConfig`,
      `UAshenCombatVFXSubsystem` + outward blood spray + bounded persistent Fab `BloodDecals`, `UAshenBladeTrailComponent`,
      on-disk `DA_Weapon_ArmingSword` with `FName` NodeIds & AssetManager registration, enemy weapon `DuplicateObject`
      isolation), mapped Arming Sword to Kruber's 7-node 1H Sword (`L1/L2/L3 Overhead AP`, `H1<->H2` sweeps, Sasuke
      open-palm blade-brace `Push`, `PushAttack`), and centered Motifect `A_John_1P_Kick` (`peak_x=-0.033 m`, Kick aim
      Hayden-approved 2026-12-08). Branch 5 (`a16/combat-polish-and-trail-bisect`, Checked 2026-12-08): ran Claude's
      4-variant blade trail bisect (proved pale ~10% opacity + edge-on horizontal angle), upgraded `M_Ashen_BladeTrail`
      (high-contrast dual-band charcoal wake + silver edge) + crossed perpendicular strip + frozen-frame pixel-delta gate
      (`3,610` px, `max_diff=89.7`); added reusable per-node `FAshenComboCameraFeel` across all 7 Kruber nodes;
      re-authored true high-overhead `L3` (`+98.3 cm` above viewport) & zero-clipping Sasuke `Push` (`min_signed_clear=4.05 cm`);
      fixed `HitArmor` clang-on-flesh with target armor checks + dual-layered meaty `HitFlesh`/`HitFleshHeavy` + ear-safe
      `90 ms` `PropShatter` throttle; upgraded floor blood decals to 60 s damage-scaled multi-splat clusters (wall-only
      `MI_Blood_Trail`, lethal-only pools — **Blood & Sasuke Push Hayden-approved 2026-12-08**). Branch 6
      (`a16/remove-legacy-dismemberment`, **Hayden-approved 2026-12-08**): deleted legacy static-chunk dismemberment (`Content/Art/Meshes/Dismemberment/*`,
      `SpawnSeveredPhysicsChunk`, phantom-helm bone hiding) leaving clean full-body ragdoll on death; fixed unblocking Push/Kick
      and heavy flesh hits from spawning bogus guard-break/metal sparks. Next active task (Hayden Option A): **A2 — AI architecture rebuild (Enemy 3P Fab Anims + StateTree AI + Combat Director)**, then **A3 Goblin slice + real live Dismemberment + in-hand physical drops / Skyrim-style body looting**.
- [x] **A2 — AI architecture rebuild (Hayden-approved & merged to `main` 2026-12-08)** (phase 3 — humanoid swordsmen / Rival Climbers + Fireball Mage; all 3 branches Hayden-approved & merged):
      - [x] **Branch 1 (`a2/enemy-anim-foundation`, Hayden-approved 2026-12-08):** 37 AniBearlee + SoerGame 3P clips retargeted onto `SK_Ashen_MetaHuman` (strict grounded height gate + baked `130 cm` Windup-only root-motion horizontal `A_Enemy3P_Thrust`), `BS_Enemy3P_CombatLocomotion` (23 samples), 14 `HermiteCubic` `AM_Enemy3P_*` Montages from `Enemy3P_MontageTimings.json`, `A_Enemy3P_HandPose_Combat` + post-`DefaultSlot` `LayeredBoneBlend` dual-hand finger grip (`2.20–2.84 cm` hilt wrap), `ABP_Ashen_Enemy3P`, CMC root motion + Windup-only `MotionWarping`, standing Timed Parry recoil vs kneeling Posture Break, replicated attack state + `MulticastPlayHitReaction`, parry spark glint deleted.
      - [x] **Branch 2 (`a2/statetree-brain`, Hayden-approved 2026-12-08):** UE 5.9 StateTree (`ST_Ashen_HumanoidCombat`) + C++ tasks/evaluators + Detour Crowd + any-player perception replacing legacy `EAshenDuelAIState` `Tick` switch; `UAshenCombatDirectorSubsystem` wired with 6 data-driven `Aggression`/`Defense` `UAshenEnemyArchetype` DataAssets (`/Game/Data/AI/DA_Archetype_*`); deleted legacy `L_CombatGauntlet.umap` / `FAshenDuelWaveConfig` / `AshenDuelWaveDataAsset.{h,cpp}`.
      - [x] **Branch 3 (`a2/squad-barks-testroom`, Hayden-approved 2026-12-08):** DataTable squad barks (`/Game/Data/AI/DT_AshenSquadBarks`, living-ally-aware `LastSurvivor` panic & `AllyFell`), VT2 directional screen-edge off-screen warning (`ClientNotifyOffScreenThreat`), differentiated Frontliner (`Thrust`) / Skirmisher (`DashAttack`) gap-closers & wide flanking orbit, systemic caster friendly-fire schema + 2-spell Pyromancer kit (`Fireball` AoE + single-target `FireBolt` fallback) + active lateral sightline-seeking + planted cast lock, local-1P upright idle & `LookDownEyeOffsetCm=(17,0,9)`, athletic 8-dir 1H-sword locomotion + upper-body blend (shield clips kept on disk for future Sword-and-Shield Rival Climbers), and live 1v1 Duel + 1v3 RPG Party arena stations + verified NavMesh in `/Game/Maps/L_CombatTestRoom`.
      *Foundation merged 2026-12-07 (unwired):* `docs/research/RPG_PARTY_AI_DESIGN.md`, `UAshenCombatDirectorSubsystem`,
      `UAshenEnemyArchetype`, 12-enemy 120 s soak test, deterministic `FRandomStream` on legacy duel AI (`fix/ai-combo-flake`).
- [ ] **A3 — Goblin pack vertical slice (ACTIVE)** (phase 4): nocturnal Floor 1 goblin (`~140–150 cm` Skaven hunch, Concept C), director + attack tokens, pack of ~8 vs arming sword + kick + surge, first real live dismemberment pass + in-hand physical drops / Skyrim-style body looting (`docs/DECISIONS.md`):
      - [x] **Branch 1 (`a3/goblin-asset-and-anims`, Hayden-approved & merged to `main` 2026-12-08):** Meshy 7.1 Cycles-baked 22k/2K PBR Goblin (`0.00%` miss, LookDev Studio Gate 2 pass), 54-bone UE5 rig with closed-scowl rest reshape & animated `jaw` bone, 13/13 gore-bone `PhysicsAsset`, forged Cleaver & Shiv, UE5-verified `weapon_r_socket` (`dot_Z=1.000`, `idx=4.66/mid=3.72 cm` wrap), 32 retargeted clips (Attempt #2: shieldless 1H idle/loco, 1H slashes, forward `+Roll` hunch, animated jaw, clenched fist), `ABP_Ashen_Goblin`, `UAshenEnemyVisualProfile` (`VP_Ashen_Goblin_Floor1`), `DA_Archetype_GoblinSwarmer`, Mutable teardown on non-humanoids + deferred TestRoom spawn, and `L_CombatTestRoom` `[B]` 1v1/1v3 preview.
      - [ ] **Branch 2 (`a3/live-dismemberment-and-drops`, Checked & pushed `origin/a3/live-dismemberment-and-drops` — live PIE test parked open while Hayden is away from PC):** `Config/Gore/Goblin.json` 9-zone plane-cut stumps & limb-only PhysicsAsset gibs (`DA_Gore_Goblin_Floor1`), survivable limb loss (right arm drops cleaver & disarms + bleed, leg = downed bleed-out, head = instant kill), physical in-hand weapon drops (`AAshenDroppedWeaponPickup`), Skyrim-style `[X]` Slate corpse loot menu (click/`[R]` Take All/`[C]` Coin & Cores, atomic `EntryId` co-op), and `[C]` crosshair currency quick-loot. Open items when Hayden returns to PC: live PIE sign-off, `[RULE-5 REVIEW]` (`5729598`, `cca1b8d`), and `[C]` quick-loot vs Quick Push priority near corpses.
      - [ ] **Branch 3 (`a3/goblin-pack-ai-and-slice`, Checked & pushed `origin/a3/goblin-pack-ai-and-slice` — branched off Branch 2 for combined live PIE sign-off):** nocturnal Goblin horde AI (4 mid-fight stall causes fixed, laser-locked Goblin chase gaze via `clavicle_r`/`clavicle_l` arm-only blend + stabilized `A_Goblin_Idle`, continuous `WalkSpeed` tangential prowling + mid-brawl wait-ring feral taunts so waiting goblins never freeze in idle, species-gated no human comms, bounded `0.80 s` feral roar on detect & disengage chase-rally, `455/690 cm/s`, `Aggression=0.92`, `0` block, 7 extra owned-vault clips incl. trimmed `ShivStab` + `BeastPounce` across all 5 attack vectors + `A_Goblin_LegCrawl` preview clip on disk, Cleaver/Shiv mix, sole-source `UAshenLootTableDataAsset`s), Director co-op shared cap (`2` solo / `3` duo per squad), zero dungeon pop-in spawns (regroup/flee survivors sprint at `610 cm/s` to the next uncleared room's real `FAshenDoorSocketDef` doorway to alert & tuck into staggered choke-point ambush stances, or bolt for Room 0 exit), full-room world-geometry LOS alerts (`1800 cm` cap), real radial Block-Push shove (`940 cm/s` + `175` lift + `MaxCleave=8`, clears root-motion montages), `[Z]` quick-loot currencies (pure `[C]` Quick-Push), Test Room HUD banner fix + gib/drop sweep on reset, wired in `L_CombatTestRoom` (`[B]` 1v1/1v3/1v8/1v12), `L_DungeonGym` (`[B]` 10 on-demand; cleared `default_game_mode` override), and pure Floor 1 Goblin `L_MiniDungeon` (`3/5/4/6/7/8/12/12` across all rooms; legacy Ash Hound/Troll/Guardian held for A4). Open items for Hayden: live PIE re-test sign-off + `[RULE-5 REVIEW]` (`2594d54`, `d2fcbfb`, `8cc6dd3`, `d21ff47`, `a08293b`, `939df6f` + `PRONE_CRAWL_CLIPS`) → **A3.5 playtest**.
- [ ] **A3.5 — First real playtest (goblin slice):** Hayden plays ~10 min in `L_DungeonGym` with a short "judge only /
      known broken" card → fun yes/no + notes.
- [ ] **A4 — Floor 1 roster v1:** goblins (fodder + at least one variant role), wolves (pack flankers, reuse Ash
      Hound), troll (early elite, reuse Highland Troll), one Rival Climber squad (`SquadBudget` sequencing tuned in PIE,
      Hayden 2026-12-07). Each gets distinct behaviour, not a reskin.
- [ ] **A5 — Pacing:** encounter mixing/director so 10 minutes has rhythm (research phase 5).
- [ ] **A6 — Milestone A playtest → fun? yes/no + notes.**

## Milestone B — Dungeon Diving & Progression
- Generated multi-room dungeons that flow (mission graph → room templates; `docs/research/GENERATION_TOOLING_RESEARCH.md`
  §4), loot, attribute/proficiency/class growth. *Spike C merged 2026-12-07:* `tools/dungeon/mission_graph.py` + fail-closed
  validators (`500/500` seeds, `10/10` planted defects caught).

## Milestone C — Floor 1 Vertical Slice
- Generated Floor 1 terrain (own heightmap/erosion pipeline + UE Landscape + PCG; free/non-commercial tools for
  look-dev), village hub, multiple dungeons, boss, co-op playable with a friend.

## Milestone D — Scale-Up Generation
- One seed + recipe per floor (`FloorSpec.json`), `build_floor.py --floor N --seed S` regenerates a floor headlessly.
  Learning path in the generation research doc.

## Polish list (not scheduled)
- Gear mm-fit items from DEVLOG Session 31 (shield rear handle, crossguard seam/UVs, belt/scabbard, cuff flare),
  replace temporary `Starter_Boots`, cloak clipping, reproducible base body FBX/blend (`ASSET_SOURCES.md`),
  `GripTightness` relaxed↔squeeze hand-pose pulse on windup/hit (parked from A1.5 T3, Hayden 2026-12-07),
  enemy ragdoll physics-asset joint/damping tuning (Hayden PIE 2026-12-08: falls stiff / "rigor mortis", low priority),
  Test Room co-op client RPC + replicated arena HUD status (replace host-only `GetAuthGameMode` HUD prompt when multi-client Test Room is needed),
  and optional pre-final 1P `CameraFeel` + SFX mix fine-tuning.

## Open questions for Hayden
- None blocking Milestone A right now (flag commits `5d97419`/`07c20f4`, Battle Surge tuning, and A1.5 render-and-critique workflow approved 2026-12-06).
