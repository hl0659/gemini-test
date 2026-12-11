# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-10 — Gemini (Builder) + Claude (Consult/Cold-Review) — A4 Branch 2: Highland Troll Cave Brute, Ground-Slam Shockwave & Plane-Cut Gore   (branch: a4/highland-troll, commits: 5499bae..HEAD)

Status: Checked (pending Hayden live PIE sign-off + `[RULE-5 REVIEW]` approval of test commit & thresholds)

Changed:
- `docs/DECISIONS.md`, `docs/ROADMAP.md`, `docs/ASSET_SOURCES.md`, `docs/CODEBASE_MAP.md`: recorded Hayden's Floor 1 ecology call (Goblin Warren in `L_MiniDungeon`, Ash Hound deferred to Milestone C) and Highland Troll design calls.
- `tools/blender/{build_troll_maul,rig_highland_troll_ue5,build_troll_gore_parts}.py`, `tools/pipeline/socket_contract.json`, `tools/{ue5_apply_socket_contract,ue5_import_troll_assets,ue5_import_troll_gore,ue5_retarget_troll_anims,ue5_build_enemy_ai_assets}.py`, `Config/{Gore/HighlandTroll.json,Animation/HighlandTroll_MontageTimings.json}`, `Content/Art/{Characters/Monsters/SKM_Monster_HighlandTroll/*,Meshes/Weapons/{SM_Weapon_TrollMaul_01,TrollMaul/*},Animations/HighlandTroll/*,VFX/NS_Ashen_GroundSlam_Shockwave}.uasset`, `Content/Data/AI/{VP_Ashen_HighlandTroll,DA_Archetype_HeavyBrute,DA_Gore_HighlandTroll,DA_LootTable_HighlandTroll}.uasset`: built 2K PBR iron-bound basalt `SM_Weapon_TrollMaul_01` (`2,596` tris, `205.5 cm`, `UCX_` + simple drop collision), re-rigged `SKM_Monster_HighlandTroll` onto canonical 54-bone UE5 rig (`232.33 cm`, `unweighted=0`, animated `jaw`, clenched 5-finger maul fist, 13/13 gore PhysicsAsset), built 9-zone plane-cut stumps + gibs, retargeted 35 rage-bound beast clips (unified 8-dir `Walk_*` at `0.85x` & `Run_*` at `0.72x` stride-matched to `195`/`315 cm/s` with MonsterAnims hanging beast arms + forward rage hunch/snarl, `AS_Heavyttack`/`AS_TwoHandedAttack` overhead smashes, `AS_AttackInJump` leaping smash gap-closer, grounded Motifect Foot Stomp `A_HighlandTroll_Thrust` trimmed `[0.45..2.25s]` with `root->pelvis` fold + `47.3 cm` left-foot lift, standing `AS_getHit3` Parry recoil — zero human jogging, zero fencing thrust, fail-closed maul floor-clearance `>= 21.6 cm` + pelvis-grounding `>= 72 cm` + stomp-lift `>= 30 cm` gates!) into inertialized `ABP_Ashen_HighlandTroll` + 14 `AM_HighlandTroll_*` montages, built 2-layer `NS_Ashen_GroundSlam_Shockwave`, and deleted legacy Troll assets.
- `Source/AshenCombat/{Public,Private}/Ashen{AnimNotifies,EnemyVisualProfile,EnemyCharacter,EnemyVisualsComponent,CombatVFXSubsystem,Character,FirstPersonRigComponent,CombatComponent,GoreTypes,LootTypes,TestRoomGameMode,GameMode}.*`, `Source/AshenEditor/Private/Ashen{CoopPIETests,EnemyAnimBuilder,EnemyAIBuilder,Pillar2AssetBuilder}.cpp`, `Source/AshenWorld/Private/AshenDungeon{LayoutGenerator,Builder}.cpp`: wired `VP_Ashen_HighlandTroll`, server-authoritative Overhead Ground-Slam (`245 cm`) and close-range HeavyBrute Foot Stomp (`Thrust`, `225 cm`, `1.15x` posture) AoE shockwaves (direct-hit dedupe via `WasActorHitThisSwing`, Chaos crate shatter, Timed Parry cancel, `Unreliable` multicast VFX/SFX + local radial 1P camera shake), pure rage-beast `DA_Archetype_HeavyBrute` (`Aggression=0.86`, `Defense=0`, `WalkSpeed=195`, `ChaseSpeed=315`, close-range Heavy Foot Stomp `0..205 cm`), `UAshenGoreProfile::EvaluateSeverTrigger` zero-chance guards, `Montage->CalculateSequenceLength()` + `TrimAnimSequenceWindow()`, `AshenCoopPIETests` `SaveConfig()` restore fix, deleted legacy `HeavyBrute` branch, and wired Trolls into TestRoom `[B]` (1v1 / Warband), `L_DungeonGym` `[B]`, and `L_MiniDungeon` (Side Alcove + Boss Vault).
- `[RULE-5 REVIEW]` (`tools/expected_tests.txt`, `AshenCombatTests.cpp`, `AshenWorldTests.cpp`): added `AshenCombat.AI.HighlandTrollBruteAndShockwave` (live Overhead & Foot Stomp `Windup->Active->Recovery` shockwaves, direct-sweep dedupe, Timed Parry cancel, zero-block checks, earned gore thresholds, right-arm Maul drop + flee, TestRoom spawners), Side Alcove + Boss Vault Troll assertions, and live DX12 PIE captures `16_TestRoom_HighlandTroll.png`, `17_TestRoom_HighlandTroll_OverheadImpact.png`, `18_TestRoom_HighlandTroll_FootStomp.png`, & `19_TestRoom_HighlandTroll_SlamAndDrop.png`.

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (37/37 logic tests, 0 automation warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=75.4, Moved=167.4cm, Mutable=True)` & `PASS (7/7 render tests, 0 warnings/errors)` (visually inspected `16_TestRoom_HighlandTroll.png`, `17_TestRoom_HighlandTroll_OverheadImpact.png`, `18_TestRoom_HighlandTroll_FootStomp.png`, `19_TestRoom_HighlandTroll_SlamAndDrop.png`; `EditorPerProjectUserSettings.ini` confirmed `PIE_Standalone` / `1` client).
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 931 game-path refs, 35 catalog refs, 108 python files, 44 listed tests, 109 doc links, 0 problems`.
- `python tools/check_lfs_diff.py --base main --head HEAD` → verified `0 problems` after commit.
- `tools/ue5_retarget_troll_anims.py` gates → `35/35` clips pass maul floor-clearance (`>= 21.6 cm`), pelvis grounding (`>= 72 cm`; Foot Stomp `min_pelvis_z=106.1 cm`, `foot_r=14.9..17.4 cm`, `foot_l_lift=47.3 cm`, `min_maul_head_z=64.3 cm`).
- Claude cold review (`peer_claude.ps1 -Mode review`, 0 Blockers / 6 Should-fixes): fixed SF #1 (live Overhead auto-trigger + Parry cancel), SF #2 (direct-hit dedupe test), SF #6 (Side Alcove + Boss Vault room assertions), and montage active-window sync bug (`1.103s -> 0.351s`); documented SF #3–#5 below.

Not checked:
- Hayden live PIE sign-off of Highland Troll combat feel, 232 cm scale/readability, maul grip in motion, Ground-Slam dust/shake feel, and earned brute gore; 5–8 s PIE MP4; dedicated-server/multi-client `NM_Client` Ground-Slam multicast; per-frame multi-clip grip distance sweep (tested static pose `<= 7.5 cm`).

Known problems / still broken:
- `NS_Ashen_GroundSlam_Shockwave` light-grey dust blends subtly into the pure-white `L_CombatTestRoom` floor (reads stronger on darker stone floors in `L_DungeonGym`/`L_MiniDungeon`).

Needs from Hayden:
- Live PIE visual & feel sign-off on `a4/highland-troll` + `[RULE-5 REVIEW]` approval of test commit, `7.5 cm` Troll grip threshold, and non-stacking Ground-Slam damage/radius (`24` HP / `45` posture / `245 cm`).

Next step:
- After Hayden sign-off & merge to `main`, start **A4 Branch 3 (`a4/rival-climber-squad`)**.

---

## 2026-12-09 — Claude Sonnet (Builder) + Gemini (Cold Reviewer) — Infra/Arch Hardening (Tasks 1–3)   (branches: infra/lfs-ci-and-nightly-cook, refactor/character-components, coop/net-contract-and-smoke)

Status: Checked (Tasks 1–3 merged to `main` 2026-12-09; Hayden approved `[RULE-5 REVIEW]` `15fdc73`/`5618d19` incl. scoped `AshenSkillDataAsset` warning allowlist)

Changed:
- **Task 1 (`main @ b247149`):** untracked 24 legacy `ArtSource/Exports/` files + `no-retrack` rule in `tools/check_repo.py`, added diff-based Git LFS pointer guard `tools/check_lfs_diff.py` (`64` self-test assertions) in `.github/workflows/repo-checks.yml` (`lfs: false`), and added PS 5.1 nightly build/cook runner `tools/nightly_cook_check.ps1` (`50` self-test assertions; fixed `$nightly` shadowing & `[string[]]` `TryParseExact` cast during cold review).
- **Task 2 (`main @ 790a65b`):** extracted `UAshenGoreComponent`, `UAshenEnemyVisualsComponent`, `UAshenInteractionComponent`, and `UAshenFirstPersonRigComponent` (`AshenEnemyCharacter.cpp` `3,786 -> 1,988`, `AshenCharacter.cpp` `2,876 -> 1,300`; zero test modifications).
- **Task 3 (`coop/net-contract-and-smoke`, `5d992eb..HEAD`):** authored `docs/COOP_NET_CONTRACT.md` (80 lines, linked in `README.md`), added Server Reliable melee input RPCs + server-only hit/sweep/lunge authority + `FAshenImpactCueNet` (`<= 32 B`) `MulticastPlayCombatImpactFX` on `UAshenCombatComponent`, guarded non-authority `GiveAbility` and downgraded client Director log to info, and added `[RULE-5 REVIEW]` `AshenCombat.Net.CoopAuthorityAndReplicationContract` (`15fdc73`) + live 2-player `AshenPIE.CoopListenServerClientSmoke` (`5618d19`, plus reviewer fix restoring `ULevelEditorPlaySettings` / null-checking `DescribeCharacters` / `TWeakObjectPtr`).

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (36/36 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=65.7, Moved=173.7cm, Mutable=True)` & `PASS (7/7 render tests, 0 warnings/errors)`.
- `python tools/check_repo.py`, `test_check_repo.py`, `test_check_lfs_diff.py`, `check_lfs_diff.py --base main --head HEAD`, `test_nightly_cook_check.ps1` → `0 problems`, `10/10`, `64/64`, `0 problems`, `50/50`.

Not checked:
- Live 2-PC / human PIE playtest of co-op RPC feel; real `RunUAT BuildCookRun` cook run (`-DryRun -Cook` only); dedicated-server skip (`NM_DedicatedServer` code-reviewed only).

Known problems / still broken:
- Milestone B co-op gaps documented in `docs/COOP_NET_CONTRACT.md` (`UAshenAttributeSet` replication, skill replication / `AshenSkillDataAsset` `SupportsObject` warning scoped-allowlisted in `CheckVerify.ps1`, fireball & equipment loadout replication, `AAshenDungeonGameMode` Player-0 assumptions).

Needs from Hayden:
- Nothing — all 3 hardening tasks merged to `main` (2026-12-09).

Next step:
- Start **A4 Branch 2 (`a4/ash-hound`)**.

---

## 2026-12-09 — Gemini + Claude (Consult/Cold-Review) — Overnight VT2 Combat Feel Polish (P0–P5)   (branch: polish/vt2-feel, commits: a7f2550..HEAD)

Status: Hayden-approved (2026-12-09 live PIE sign-off: zero bogus metal SFX, grounded Push improved, zero teleporting lunges, sword trail fine, new hit-anchored parry/block sparks improved, SFX clean/functional though slightly dull/90s — queued for later polish; `[RULE-5 REVIEW]` `be26cb4`, `36b85cb`, `bfdcb9e`, `405d052` approved; merged to `main`)

Changed:
- **P0 Harness (`a7f2550`, `[RULE-5 REVIEW]` `be26cb4`):** added 60 fps fixed-timestep PIE capture (`AshenVT2CaptureTests.cpp` + `tools/vt2_harness.py`), optional audio/VFX telemetry (`AshenAudioSubsystem`, `AshenCombatVFXSubsystem`), `peer_claude.ps1` npm PATH fallback, and fail-closed luma/pelvis/foot-Z/quat-geodesic checks.
- **P1 Grounded Push (`a79c758`, `[RULE-5 REVIEW]` `36b85cb`, `824e594`, `docs/DECISIONS.md`):** replaced airborne `LaunchCharacter(940+175 Z)` + `StopAllMontages(0.0)` with grounded CMC `FRootMotionSource_ConstantForce` using `/Game/Data/Combat/Curve_PushStaggerDecay` (`Duration=0.38s`, `PeakSpeed=585 cm/s`, `HeavyTargetShoveScale=0.42`, `0.68s` stagger lock) + immediate `0.06s` directional hit-react crossfade (`max_delta_z=0.0/1.2 cm`, `airborne=0`, `disp=122.7 cm`).
- **P2 Goblin Fluidity (`511ec11`):** added `UAnimGraphNode_Inertialization` + inertialized montages/blends on `ABP_Ashen_Goblin` & `ABP_Ashen_Enemy3P`, smoothed `GroundSpeed`/wrap-safe `DirectionDeg`/`UpperReadyWeight`, and fixed `BakeWindupRootMotionLunge` frame-0 root-offset teleport + floor grounding on `A_Goblin_BeastPounce` & `A_Goblin_ShivStab` (`quat pop 79.26° -> 34.79°/f`, `dir jump 178.08° -> 32.63°`, `0` Meshy spend).
- **P3 Combat SFX (`80f7758`, `70e2e12`, `docs/ASSET_SOURCES.md`):** built 41 layered 48 kHz VT2/CC0 WAVs (`tools/build_vt2_sfx_pack.py`, `tools/ue5_export_vt2_sfx_sources.py`, `80 CC0 Creature SFX` feral goblin shrieks/shaman rally), bumped `SConc_CombatImpact` `MaxCount=6` (`STOP_OLDEST`), enabled no-repeat randomization on all 17 SoundCues, routed combat/character direct sounds through `PlaySpatialSoundDirect` (`bUseImpactConcurrency=false` default so footsteps/vocals never steal cleave slots), and generated `Saved/QA/VT2/sfx_reel.wav` (Variant A default + Variant B audition).
- **P4 Combat VFX (`8947506`, `70e2e12`):** upgraded `NS_Ashen_Blood_Hit` to 2-emitter arterial mist + velocity-stretched droplets, added `NS_Ashen_Push_AirWave`, tightened Parry/Block sparks + dedicated-server-safe bounded (`max=3`) 2-frame amber `SpawnImpactFlashLight`, and refined `AshenBladeTrailComponent` to a translucent dual-band steel-air wake (`spawn_to_visible=0/0 f`, blowout `0.25%/1.165%`).
- **P5 1P Combat Feel (`beac788`, `70e2e12`):** tuned `DA_Weapon_ArmingSword` to VT2 Kruber 1H Sword cadence (`L1 190/135/290`, `H1/H2 330/150/280`, `Push 100/90/180` with `54 ms` Push→PushAttack), snappy micro-hitstop (`30–54 ms`), non-nauseating `FAshenComboCameraFeel`, data-driven local-only `Arms1PFramingOffsetCm` (`tools/ue5_tune_vt2_1p_feel.py` with saved DA read-back + auto `ue5_export_1p_swing_path.py`).

- **Hayden Live PIE Feedback Fixes (`af5ca16`..HEAD, `[RULE-5 REVIEW]` `bfdcb9e` + variant assertion):** eliminated metal-on-metal SFX on normal swings/flesh/push/unarmored-goblin posture breaks (`WAV_SwingingBlade053/061/062` & `WAV_SwordBladesClash` removed; VT2-spectrum-calibrated `build_vt2_sfx_pack.py` + fail-closed anti-metallic gate `hi<=7.5%`/`air<=2.0%`; `PostureBreak` metallic clang/sparks gated on `IsMetalArmorHit`; no stray wall clang after hitting an enemy), tuned Push shove to `410 cm/s × 0.36 s` (`81.6 cm` grounded, stays in Heavy H1 range) + `1.12 s` semi-stagger with slowed `0.52x` hit-react play-rate for exact Push→Heavy punish, replaced sideways-spinning Goblin `AM_Goblin_DashAttack` (`-75°`) / `AM_Goblin_LeapAttack` (`-88°`) / `AM_Goblin_SlashLeft_Alt` (`-56°`) on `VP_Ashen_Goblin_Floor1` with grounded forward lunges (`BeastPounce`/`Thrust`/`ShivStab`, `|end_yaw|<=5.1°`, Goblin `MaxTotalWarpCm=155 cm`), rebuilt `M_Ashen_BladeTrail` (`const_a=0.08, const_b=0.45`) + dark charcoal `AshenBladeTrailComponent` palette, and replaced the looping vertical `NS_Sparks08` firework fountain on `DA_Weapon_ArmingSword` with bespoke 3-layer one-shot `NS_Ashen_Sparks_Metal`/`NS_Ashen_Sparks_Parry` + 2-layer `NS_Ashen_GuardBreak_Shock` (`M_AshenVFX_SparkFlash` 4-point anisotropic star glint + `M_AshenVFX_SparkNeedle` white-core/molten-gold velocity-stretched needles + cascading micro-embers; fixed `ApplySpecToHandle` double-multiplied `VelocityStretchY` and removed `0.22 s` premature `AutoDeactivateSeconds` on sparks).

Checked (command → result):
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (35/35 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=67.3, Moved=173.0cm, Mutable=True)` & `PASS (6/6 render tests)`.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 855 game-path refs, 34 catalog refs, 100 python files, 41 listed tests, 101 doc links, 0 problems`.
- `python tools/vt2_harness.py --scenarios VFXBright,VFXDark --vfx-diff --out-dir Saved/QA/VT2/spark_upgrade` → `VFXDark`: `spawn_to_visible=0 f`, `max_blowout_pct=0.438%`, `Niagara=4, ImpactFlash=1`; `VFXBright`: `max_blowout_pct=0.015%`; visually inspected `vfx_dark_60fps.mp4`, `vfx_dark_sparks_slowmo.mp4`, `vfx_bright_60fps.mp4`, and `f_0055..f_0064` via `read_file`. Earlier push/audio check: `push_disp=81.64 cm`, `airborne=0`, `VT2_SFX_PACK_OK wavs=41 reel_peak=-1.62dBFS` (`hi_pct<=0.29%`).

Not checked:
- Hayden live PIE sign-off of combat feel, VFX, SFX (Variant A vs B in `Saved/QA/VT2/sfx_reel.wav`), and 1P framing; 2-client `NM_Client` co-op simulated-proxy smoothness; `[RULE-5 REVIEW]` approval of `36b85cb` & `be26cb4`.

Known problems / still broken:
- `L2` (`A_John_1P_Exouch_L2_SlashLR`) retains a 2-frame (`33 ms`) bottom-right `Arms1P` cuff glimpse (stopped at 2-attempt cap); `AshenDungeonGameMode.cpp:396,403` ambient sounds still call `PlaySoundAtLocation` (noticed, not touched); impact cues are not yet NetMulticast-replicated to remote co-op clients (pre-existing).

Needs from Hayden:
- Nothing — signed off & merged to `main` (2026-12-09).

Next step:
- Run 3-step Infra/Architecture hardening via Claude (Sonnet) Builder + Gemini Reviewer (diff-based LFS CI + `ArtSource/Exports` untrack + local nightly cook check → Character component split → Co-op networking contract + 2-player PIE test), then **A4 Branch 2 (`a4/ash-hound`)**.
