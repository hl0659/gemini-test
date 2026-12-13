# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-13 — Gemini — Multi-Skeleton UE5 Retargeter & A4 Ash Hound Anim/PIE Combat Fixes   (branch: a4/ash-hound, commits: 3c2f23f..4606074)

Status: Checked (awaiting Hayden live PIE sign-off; `[RULE-5 REVIEW]` commits `452dbe2` & `4606074` flagged)

Changed:
- `tools/ue5_retarget_rig.py`, `tools/run_retarget_rig.ps1`, `tools/test_retarget_rig_profiles.py`, `Config/Animation/RigProfiles/{ash_hound,fab_wolf,fab_fox,fab_barghest}.json`, `Config/Animation/RetargetManifests/ash_hound_fab_wolf.json`: built reusable data-driven UE 5.9 `IKRig` (FBIK) + `IKRetargeter` batch pipeline supporting arbitrary topologies (fixed `SKM_Monster_AshHound` front-leg `clavicle_L/R` humerus chain, `purebind_armature` non-zero ref-pose root lock, and `SK_Wolf` `+30°` open-mouth bind-pose jaw hinge alignment).
- `Content/Art/Animations/AshHound/*` (18 clips + `BS_AshHound_Locomotion` + 8 `AM_AshHound_*` + `ABP_Ashen_AshHound`), `Config/Animation/AshHound_MontageTimings.json`, `Content/Data/AI/{VP_Ashen_AshHound,DA_Archetype_PackSwarmer}.uasset`: batch-retargeted Ash Hound moveset from owned Fab Wolf, deleted 8 replaced legacy placeholder clips under `Content/Art/Animations/Monsters/SKM_Monster_AshHound/`, and wired `[M]` Test Room hotkey (1v1 / 1v3 Ash Hound pack).
- **Hayden PIE feedback fixes (`88553d2`):** added `bOrientBodyToMovement` on `UAshenEnemyVisualProfile` (`VP_Ashen_AshHound=true`) so `PositionForSlot` turns quadrupeds along their orbit tangent and `UAshenEnemyAnimInstance` drives `DirectionDeg` from yaw turn rate (`Walk_L`/`Walk_R`/`Run_L`/`Run_R`, zero sideways crab-walk) while `MeleeAttack` still snaps onto target at `14.0` during windup; added `UAshenEnemyAnimBuilder::PrependQuadrupedCoilWindup` (0.34–0.42s crouched predator bow + folded elbows/hocks + bared `+28°` jaw + 0 cm root drift before explosive uncoil) on `Bite` (`75 cm` RM), `RunBite` (`253.5 cm` RM), and `JumpBite` (`246.5 cm` RM) with `motion_warp_windup=false` and `MinReadableWindupSec=0.52s`; wired `RoleWindupSFX` (`MS_Ashen_HoundSnarl`) and `RoleImpactSFX` (`MS_Ashen_HoundBite`) into the `bUseEnemyAnimBP` phase branch; tuned `PackSwarmer` spacing/weights (`140..240 cm`) and `IdealStopDistCm=85 cm`.
- `[RULE-5 REVIEW]` (`452dbe2`, `4606074`): shifted legacy-monster regression check in `AshenCombatTests.cpp` to `HeavyBrute`, added `AshenCombat.AI.AshHoundVisualProfileAnimAndTestRoom` (`tools/expected_tests.txt` = 37) with live-world coil-hold (`0.0 cm` at `0.30s`) + physical RM capsule lunge (`177.2 cm` across `AM_AshHound_JumpBite`) assertions, and added live 1P DX12 PIE shot `16_TestRoom_AshHoundPack.png` to `AshenPIE.CombatTestRoomShowcase`.

Checked (command → result):
- `python tools/test_retarget_rig_profiles.py` → `TEST_RETARGET_RIG_PROFILES_OK (8/8 checks)`.
- `.\tools\run_retarget_rig.ps1 -Manifest Config/Animation/RetargetManifests/ash_hound_fab_wolf.json` → `RETARGET_RIG_ALL_OK manifest=ash_hound_fab_wolf clips=18`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (37/37 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=57.3, Moved=212.6cm, Mutable=True)` & `PASS (7/7 render tests, 0 warnings/errors)`; visually inspected 8-frame `JumpBite`/`Bite` coil sheet (`minPawZ=-3.2/-1.7 cm`) and `Saved/QA/CombatTestRoom/16_TestRoom_AshHoundPack.png`.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 910 game-path refs, 34 catalog refs, 105 python files, 44 listed tests, 109 doc links, 0 problems`.

Not checked:
- Hayden live PIE combat feel / animation re-test in `/Game/Maps/L_CombatTestRoom` (`[M]`), 5–8 s PIE MP4 capture, plane-cut gore profile for Ash Hound, or dungeon room pack placement (`L_MiniDungeon`).

Known problems / still broken:
- `A_AshHound_Idle` front toes dip `-3.0 cm` and `A_AshHound_Run_F` front paws hover `+6.9 cm` min Z (stopped at 2-attempt cap on UE5 FBIK tuning; source Fab Wolf run is indie-grade).
- Ash Hound plane-cut gore (`DA_Gore_AshHound`) not authored yet (queued next on `a4/ash-hound` after Hayden PIE animation sign-off).

Needs from Hayden:
- Live PIE re-test in `/Game/Maps/L_CombatTestRoom` (press `[M]` for 1v1 / 1v3 Ash Hound pack) + `[RULE-5 REVIEW]` approval of `452dbe2` & `4606074`.

Next step:
- After Hayden PIE sign-off on Ash Hound circling/windup/lunge feel, add Ash Hound plane-cut gore & wire packs into `L_MiniDungeon` / `L_DungeonGym`.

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
