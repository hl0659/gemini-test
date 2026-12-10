# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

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

---

## 2026-12-09 — Gemini + Claude (Consult/Review) — A4 Branch 1: Reckless Goblin Shaman & Test Room Monster Color Wall   (branch: a4/goblin-shaman, commits: 577091e..HEAD)

Status: Hayden-approved (2026-12-09; `[RULE-5 REVIEW]` commits `20890f2` & `7eeeb07` approved; Claude cold-reviewed 0 Blockers / 6 Should-fixes resolved; staff drop collision fixed; merged to `main`)

Changed:
- `tools/blender/onboard_goblin_shaman_staff.py`, `tools/ue5_import_goblin_assets.py`, `tools/ue5_retarget_goblin_anims.py`, `tools/ue5_build_combat_test_room.py`, `Config/Animation/Goblin_MontageTimings.json`, `Content/Art/{Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01,Meshes/Weapons/GoblinShamanStaff/{M_GoblinShamanStaff,T_GoblinShamanStaff_*},Characters/Monsters/Goblin_Floor1/MI_Ashen_Goblin_Shaman,Animations/Goblin/A_Goblin_{CastFireball,ShamanRally},Animations/Goblin/Montages/AM_Goblin_{CastFireball,ShamanRally}}.uasset`, `Content/Maps/L_CombatTestRoom.umap`: onboarded Hayden's Hyper3D sculpted Goblin Shaman Staff (`6,733` tris, `148.0 cm`, leather grip at `(0,0,0)`, violet crystal at `+70.0 cm`, `UCX_`, 2K PBR + `4.2x` emissive `M_GoblinShamanStaff`, deleting replaced procedural staff), created darker burnt-ochre ritual war-paint `MI_Ashen_Goblin_Shaman`, retargeted & root-rotation-grounded Motifect `cast_fireball`/`cast_dark_summon` clips into `AM_Goblin_CastFireball` & `AM_Goblin_ShamanRally`, and added the 4-monster Floor 1 Color-Validation Wall (`ColorWall_*`, `NoCollision`, `can_ever_affect_navigation=false`, `6500K` front fill) along the West wall of `L_CombatTestRoom`.
- `Source/AshenCombat/{Public,Private}/AshenGameplayTags.{h,cpp}`, `AshenEnemyVisualProfile.{h,cpp}`, `AshenEnemyArchetype.{h,cpp}`, `AshenAIController.h`, `AshenEnemyCharacter.{h,cpp}`, `AshenEnemyStateTree.cpp`, `AshenTestRoomGameMode.cpp`, `AshenGameMode.cpp`, `Source/AshenEditor/Private/AshenEnemyAIBuilder.cpp`, `Source/AshenWorld/{Public/AshenDungeonTypes.h,Private/AshenDungeon{LayoutGenerator,Builder}.cpp}`, `Content/Data/AI/{VP_Ashen_Goblin_Shaman,DA_Archetype_GoblinShaman,ST_Ashen_HumanoidCombat}.uasset`: implemented Reckless Goblin Shaman (`EAshenEnemyRole::Goblin`, `bIsRangedCaster=true`, `bRespectsFriendlyFire=false`, seeded `3.8°` spread, staff-tip muzzle & ember light, cooldown-gated `Skill.Goblin.ShamanRally` Pack Frenzy buff `+22%` move / `+18%` attack speed for `6 s` in `1250 cm` radius, right-arm sever physically drops `GoblinShamanStaff`, disables casting & enters `ShouldFleeOrRegroup`) and wired Shamans into TestRoom `[B]` (`1v3`/`1v8`/`1v12`), `L_DungeonGym`, and deeper `L_MiniDungeon` rooms (preserving room enemy counts).
- `[RULE-5 REVIEW]` (`20890f2` + review-hardening commit): added `AshenCombat.AI.GoblinShamanRecklessCasterAndRally` (`tools/expected_tests.txt` = 35; verifies assets, validation guards against `RivalSwordsman` & non-caster Goblin VP, reckless `PickClearRangedSpell`, live StateTree Pack Frenzy rally + expiry, friendly-fire Cinderball detonation on Player + Swarmer, right-arm staff drop + post-stagger flee, fail-loud `AddError` guards) and live DX12 PIE captures `14_TestRoom_MonsterColorWall.png` & `15_TestRoom_GoblinShamanPack.png` in `AshenPIE.CombatTestRoomShowcase`.
- Claude cold-review fixes (0 Blockers, 6/6 Should-fixes + Nits resolved): kept Rival Pyromancer cast play-rate at `1.0x`, restored archetype tint on Frenzy expiry, destroyed broken deferred dungeon spawns on missing `ArchetypePath`, replicated `FrenzyMoveSpeedMult`/`FrenzyAttackSpeedMult` for co-op clients, enforced caster `VisualProfile` staff light + cast/rally montage checks inside `Validate()`, and added `HasRallyableAlliesInRadius`.
- `tools/ue5_import_goblin_assets.py`, `tools/ue5_import_goblin_gore.py`, `Content/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01.uasset`: enabled UCX + fail-closed simple collision body generation on weapon imports so the dropped Hyper3D staff rests on the floor instead of falling through on Shaman death/arm-sever.

Checked (command → result):
- `tools/blender/build_goblin_weapons.py`, `ue5_import_goblin_assets.py --shaman-only`, `ue5_retarget_goblin_anims.py` (`ASHEN_GOBLIN_SHAMAN_CLIPS_ONLY=1`), `ue5_build_combat_test_room.py`, `ue5_build_enemy_ai_assets.py` → `GOBLIN_WEAPONS_OK`, `GOBLIN_SHAMAN_CLIPS_OK clips=2`, `TESTROOM_EXIT=0`, `ENEMY_AI_ARCHETYPES OK 8/8`, `ENEMY_AI_STATETREE_OK states=8 ready=1`.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, `[TESTS] PASS (35/35 logic tests, 0 warnings/errors)`, `[TESTS][RENDER] PIE telemetry OK (FPS=79.2, Moved=142.2cm, Mutable=True)` & `PASS (6/6 render tests)` (visually inspected `14_TestRoom_MonsterColorWall.png` and `15_TestRoom_GoblinShamanPack.png`).
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 865 game-path refs, 34 catalog refs, 94 python files, 41 listed tests, 101 doc links, 0 problems`.

Not checked:
- Hayden live PIE sign-off of Monster Color Wall colors (Goblin Swarmer, Goblin Shaman `MI_Ashen_Goblin_Shaman` + Staff, Ash Hound, Highland Troll), live Goblin Shaman cast/rally feel, and friendly-fire balance in `L_CombatTestRoom` / `L_MiniDungeon`; multi-client `NM_Client` co-op; 5–8 s PIE MP4.

Known problems / still broken:
- Shaman rally chant reuses pitched-up `FeralRoarSFX` (`1.48..1.72x`) as a `$0` placeholder; `ColorWall_GoblinShaman_StaffDisplay` stands next to the A-pose Shaman on the Color Wall rather than gripped in its A-pose hand (held in-hand on live Shamans).

Needs from Hayden:
- Nothing — A4 Branch 1 (`a4/goblin-shaman`) signed off and merged to `main`; Ash Hound & Highland Troll colors validated on the Test Room wall.

Next step:
- In a new chat, start **A4 Branch 2: Ash Hound upgrade + plane-cut gore** (using validated Ash Hound colors).

---

## 2026-12-08 — Gemini + Claude (Consult/Review) — A0 Look-Down Fix: 3-Component Mutable Body1P & Removal of HideBoneByName Hack   (branch: a0/mutable-body1p-lookdown, commits: c6c19fc..HEAD)

Status: Hayden-approved (2026-12-08; `[RULE-5 REVIEW]` commits `fab380f`, `692e5e5` approved; merged to `main`; A0 and A3.5 closed)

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
- Nothing — A0 and A3.5 signed off; moving into **A4 — Floor 1 roster v1**.

Next step:
- **A4 — Floor 1 roster v1:** Goblin variant + Wolves (Ash Hound) + Troll (Highland Troll) + Rival Climber squad.
