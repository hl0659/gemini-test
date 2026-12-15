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

## Work lanes (studio workflow, Hayden-approved 2026-12-14; rules in `AGENTS.md` v3.0)
- **Owner of this file:** John (project manager bot). Builders report in `docs/devlog/<branch>.md`, not here.
- **Code lane — gate: Kael.** **Art/Animation lane — gate: Tychus.** Animation branches need both gates.
- Gate-approved branches go into the throwaway `dev` branch for the **daily Review Build**; `main` takes each branch
  on its own after Hayden approves it.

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
- **Not good:** Ash Hound / Highland Troll / A4 Floor 1 roster AI & anims not rebuilt yet (A4), multi-client `NM_Client` replication soak not run yet (Milestone B).

---

## Process
- [x] Adopt `AGENTS.md` v2.2 (Hayden-approved 2026-12-06; old `.agents/rules/*` retired, kept in git history).
- [x] Adopt `AGENTS.md` v3.0 studio workflow (`docs/studio-workflow`; workflow Hayden-approved 2026-12-14, doc text
      reviewed by Kael + Tychus).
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
- [x] **A0 — Sword grip & readability (Hayden-approved & merged to `main` 2026-12-08):** arming sword mesh (Forma-Pipe, hard surface) on `weapon_r_socket`; grip posed
      by eye in Blender around the real sword mesh, layered onto the finger bones; socket placed by eye in the posed
      hand; `GetFingerCurlProfile` curl table deleted (plan: `docs/DECISIONS.md` "The grip fix"). Free off-hand:
      loose fist near the chest in guard, out of frame during swings. Live PIE sign-off completed 2026-12-08.
      Already Checked and kept: forearm twist under Mutable, `A_John_Combat_*` wiring + root-lock, grip measurement,
      Blender arming-sword grip/poses (`5d97419`, `07c20f4`), Split-Rig `Arms1P` (`A1.5`), and 3-component Mutable
      `"Body1P"` (`a0/mutable-body1p-lookdown`, Hayden-approved 2026-12-08 incl. `[RULE-5 REVIEW]` `fab380f`/`692e5e5`):
      watertight `SM_ClipHull_1PUpperBodyMask` (`z_cut=138.0 cm`), owner-only `FirstPersonBodyMesh` (`LeaderPose`
      follower of `GetMesh()`), `HideBoneByName` & `-7 cm` shift deleted (full armed world shadow restored),
      `LookDownEyeOffsetCm=(28,0,2)` / `LookDownMinPitchDeg=-80°`, `0/0` armored & bare leaks, `442` open-edge rim verts
      `on_screen=0` at `-60°`/`-80°`, `VisualHarness` clearance `35.7–37.9 cm` (`inside_mesh_rays=0`).
      Parked with the shield: shield grip, the shield 1 cm self-test failure (-0.8 mm baseline).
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
- [x] **A3 — Goblin pack vertical slice (Hayden-approved & merged to `main` 2026-12-08)** (phase 4): nocturnal Floor 1 goblin (`~140–150 cm` Skaven hunch, Concept C), director + attack tokens, pack combat vs arming sword + kick + surge, live dismemberment + physical weapon drops + Skyrim-style corpse looting & ash-dissolve (`docs/DECISIONS.md`):
      - [x] **Branch 1 (`a3/goblin-asset-and-anims`, Hayden-approved & merged to `main` 2026-12-08):** Meshy 7.1 Cycles-baked 22k/2K PBR Goblin (`0.00%` miss, LookDev Studio Gate 2 pass), 54-bone UE5 rig with closed-scowl rest reshape & animated `jaw` bone, 13/13 gore-bone `PhysicsAsset`, forged Cleaver & Shiv, UE5-verified `weapon_r_socket` (`dot_Z=1.000`, `idx=4.66/mid=3.72 cm` wrap), 32 retargeted clips (Attempt #2: shieldless 1H idle/loco, 1H slashes, forward `+Roll` hunch, animated jaw, clenched fist), `ABP_Ashen_Goblin`, `UAshenEnemyVisualProfile` (`VP_Ashen_Goblin_Floor1`), `DA_Archetype_GoblinSwarmer`, Mutable teardown on non-humanoids + deferred TestRoom spawn, and `L_CombatTestRoom` `[B]` 1v1/1v3 preview.
      - [x] **Branch 2 (`a3/live-dismemberment-and-drops`, Hayden-approved & merged via Branch 3 2026-12-08):** `Config/Gore/Goblin.json` 9-zone plane-cut stumps & limb-only PhysicsAsset gibs (`DA_Gore_Goblin_Floor1`), survivable limb loss (right arm drops cleaver & disarms + bleed, leg = downed bleed-out, head = instant kill), physical in-hand weapon drops (`AAshenDroppedWeaponPickup`), Skyrim-style `[X]` Slate corpse loot menu (click/`[R]` Take All/`[Z]` quick-loot currencies, atomic `EntryId` co-op), plus Rule-5 commits `5729598`, `cca1b8d`.
      - [x] **Branch 3 (`a3/goblin-pack-ai-and-slice`, Hayden-approved & merged to `main` 2026-12-08):** nocturnal Goblin horde AI (4 mid-fight stall causes fixed, laser-locked chase gaze via `clavicle_r`/`clavicle_l` arm-only blend + stabilized `A_Goblin_Idle`, smooth `WalkSpeed` continuous prowling + mid-brawl wait-ring feral taunts, species-gated no human comms, bounded `0.80 s` feral roar, `455/690 cm/s`, `Aggression=0.92`, `0` block, 7 combat/loco + 8 grounded ambient owned-vault clips at `$0` spend, Cleaver/Shiv mix), sole-source `UAshenLootTableDataAsset`s with auto-collected Monster Cores on kill, partial Goblin physical loot (~55% lootable / ~45% empty) & replicated corpse ash-dissolve (empty corpses dissolve after `1.5 s` settle; lootable corpses sleep at `2.6 s` and dissolve after `[X]` open+close or `[Z]` empty), Director co-op shared cap (`2` solo / `3` duo per squad), zero dungeon pop-in spawns (fleeing survivors sprint at `610 cm/s` to the next uncleared room's real `FAshenDoorSocketDef` doorway to alert & tuck behind NavMesh-validated doorway cheeks), HUD world-geometry LOS occlusion, organic 2–3 huddle room spawns + 9-way coprime-dealt ambient & role-split ambush poses (zero on-all-fours groggy idle/ambush), full-room world-geometry LOS alerts (`1800 cm` cap), real radial Block-Push shove (`940 cm/s` + `175` lift + `MaxCleave=8`), `[Z]` quick-loot currencies (pure `[C]` Quick-Push), Test Room HUD fix + gib/drop sweep, wired in `L_CombatTestRoom` (`[B]` 1v1/1v3/1v8/1v12), `L_DungeonGym` (`[B]` 10 on-demand), and pure Floor 1 Goblin `L_MiniDungeon` (`3/5/4/6/7/8/12/12`; legacy Ash Hound/Troll/Guardian held for A4).
- [x] **A3.5 — First real playtest (goblin slice) (Hayden-approved 2026-12-08):** Hayden played the goblin slice in PIE — combat feel is solid ("definitely doesn't feel bad at all... would be a blast" with a progression/roguelike loop; looting value waits for Milestone B; SFX/VFX polish parked for later). Sword grip approved; look-down rebuilt & closed under **A0**.
- [ ] **A4 — Floor 1 roster v1 (ACTIVE):** goblins (fodder + at least one variant role), troll (early elite, reuse
      Highland Troll), one Rival Climber squad (`SquadBudget` sequencing tuned in PIE, Hayden 2026-12-07). Wolves / Ash
      Hound parked to Milestone C (Hayden 2026-12-14). Each gets distinct behaviour, not a reskin:
      - [x] **Branch 1 (`a4/goblin-shaman`, Hayden-approved & merged to `main` 2026-12-09):** Reckless Goblin Shaman (`DA_Archetype_GoblinShaman`, `VP_Ashen_Goblin_Shaman`, `MI_Ashen_Goblin_Shaman`, Hayden's Hyper3D glowing violet crystal staff `SM_Weapon_GoblinShamanStaff_01` + `UCX_`/simple drop collision, grounded Motifect `AM_Goblin_CastFireball` & `AM_Goblin_ShamanRally`, reckless `bRespectsFriendlyFire=false` Cinderballs with `3.8°` seeded spread, cooldown-gated Pack Frenzy Rally `+22%` move / `+18%` attack speed, right-arm staff drop + flee), wired in TestRoom `[B]`, `L_DungeonGym`, & `L_MiniDungeon`, plus 4-monster Test Room Color-Validation Wall (Ash Hound & Highland Troll colors Hayden-validated; `[RULE-5 REVIEW]` `20890f2` & `7eeeb07` approved).
      - [x] **Side-branch (`polish/vt2-feel`, Hayden-approved & merged to `main` 2026-12-09):** Overnight VT2 Combat Feel Polish (P0 60 fps PIE harness, P1 grounded CMC push + Push→Heavy punish stagger + instant hit-react, P2 Goblin Inertialization + zero `BeastPounce`/`ShivStab` teleport + forward-only dash lunges, P3 41-WAV anti-metallic SFX + CC0 goblin vocals + `MaxCount=6` impact pool, P4 2-emitter arterial blood + Push air-wave + charcoal steel trail + bespoke 3-layer one-shot hit-anchored sparks, P5 VT2 1P Arming Sword cadence/CameraFeel/framing; Claude cold-reviewed; `0/250` Meshy spend; `[RULE-5 REVIEW]` `be26cb4`, `36b85cb`, `bfdcb9e`, `405d052` approved).
      - [x] **Infra/Architecture hardening (Checked & merged to `main` 2026-12-09; Hayden `[RULE-5 REVIEW]` approved):**
            - [x] **Task 1 (`infra/lfs-ci-and-nightly-cook`, merged to `main @ b247149`):** untracked 24 legacy `ArtSource/Exports/` files + `no-retrack` rule in `check_repo.py` (`10/10`), diff-based Git LFS pointer guard (`tools/check_lfs_diff.py`, `64/64`) in `repo-checks.yml` (`lfs: false`), and PS 5.1 local nightly build/cook runner (`tools/nightly_cook_check.ps1`, `50/50`).
            - [x] **Task 2 (`refactor/character-components`, merged to `main @ 790a65b`):** extracted `UAshenGoreComponent`, `UAshenEnemyVisualsComponent`, `UAshenInteractionComponent`, and `UAshenFirstPersonRigComponent` (`AshenEnemyCharacter.cpp` `3,786 -> 1,988`, `AshenCharacter.cpp` `2,876 -> 1,300`; `35/35` logic + `6/6` render green, `0` test edits).
            - [x] **Task 3 (`coop/net-contract-and-smoke`, merged to `main` 2026-12-09):** `docs/COOP_NET_CONTRACT.md` (80 lines), `UAshenCombatComponent` Server RPCs + authority-only hit resolution + `MulticastPlayCombatImpactFX`, `AshenCombat.Net.CoopAuthorityAndReplicationContract` (`36/36`), and live 2-player `AshenPIE.CoopListenServerClientSmoke` (`7/7`; `[RULE-5 REVIEW]` `15fdc73`/`5618d19` incl. scoped `AshenSkillDataAsset` warning allowlist in `CheckVerify.ps1` approved).
      - [ ] **Branch 2 (`a4/ash-hound`, PARKED to Milestone C — Hayden 2026-12-14):** work stays on `a4/ash-hound`; only
            its shared multi-skeleton retargeter merged (`tools/shared-retargeter`, `main @ eec9950`).
      - Remaining A4 work is split into the two lanes below (Hayden 2026-12-14).

### Audit fix waves — animation/VFX/SFX audit (Hayden-approved 2026-12-15)
Ahead of C6 and A5: the rest of Milestone A (Rival Climber squad code and pacing) waits behind Waves 1–2. Every fix
is its own branch through the normal gates (weight metrics included) before it can enter a Review Build.
- [ ] **Wave 1 (now, parallel):**
      - [ ] Goblin locomotion floatiness (Code + Art).
      - [ ] Player 1P single-frame pops (Art).
      - [ ] Combat SFX presence, plus troll and fireball audio (Code + Art).
      - [ ] Notch B VFX blockers: Niagara fireball, Shaman cast light, troll slam at impact (Code + Art).
- [ ] **Wave 2:**
      - [ ] Goblin attacks facing the player (Art).
      - [ ] Highland Troll attack and locomotion rebuild through the shared creature path C3 (Code + Art).
      - [ ] Climber 3P attacks and locomotion (Code + Art).
- [ ] **Then:** enemy footsteps, remaining VFX/SFX and audio routing, ragdoll and 1P polish.

### Rest of Milestone A — two lanes, in order (Hayden-approved 2026-12-14)
Not strictly serial: C5 (animation slop gate) can start now; C3, C4 and C6 wait for the Highland Troll merge (C2).
**Code lane (owner/gate: Kael)**
- [ ] C1 — Fix `docs/CODEBASE_MAP.md` (verify every entry against the code).
- [ ] C2 — Land Highland Troll (`a4/highland-troll`). The shared retargeter already merged (`main @ eec9950`).
- [ ] C3 — Creature onboarding consolidation: one retarget / gore / import path, goblin and troll folded in. Before
      any new creature.
- [ ] C4 — Per-creature C++ to data: stop/warp distances on the archetype; anim builder and Test Room spawns by profile.
- [ ] C5 — Animation slop gate in the harness (with Tychus).
- [ ] C6 — A4 Rival Climber squad code, then **A5 — Pacing** (encounter mixing/director so 10 minutes has rhythm)
      with pacing telemetry. Waits behind audit fix Waves 1–2 (above).

**Art/Animation lane (owner/gate: Tychus)**
- [ ] V1 — Notch B phase 0 into the first Review Build.
- [ ] V2 — Troll + maul Notch B PBR pass (troll pass after C2 lands); $0 Goblin Shaman silhouette prop.
- [ ] V3 — Climber variety from the already-paid Meshy knight + gauntlet, plus $0 hair/hood/helm.
- [ ] V4 — 1P starter gear pass ($0 first): gloves, trousers, gambeson, bedroll.

**Parallel (doesn't block A5/A6):** `L_MiniDungeon` cube-to-kit swap (needs code), Vault Guardian import, small
highland exterior patch, fauna concepts.
**Parked:** Ash Hound (Milestone C).

- [ ] **A5 — Pacing:** delivered by Code lane C6 (above), after audit fix Waves 1–2.
- [ ] **A6 — Hayden's Milestone A playtest → fun? yes/no + notes.**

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
  and optional pre-final 1P `CameraFeel` + SFX mix fine-tuning (Hayden PIE 2026-12-09: combat SFX clean/functional but slightly dull/90s — modernize/brighten punch in a later audio pass).

## Open questions for Hayden
- None blocking Milestone A right now (flag commits `5d97419`/`07c20f4`, Battle Surge tuning, and A1.5 render-and-critique workflow approved 2026-12-06).
