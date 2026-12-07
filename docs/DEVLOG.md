# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — A1.5 review follow-ups, Kick STR scaling, hand↔grip mm table & PIE MP4   (branch: a15/review-followups, commits: 7654a3c..HEAD)

Status: Checked (build + logic tests + `A15CombatMotionCapture` 15/15 outputs + 100-frame real-input 5.0 s PIE MP4 with verified L1/Kick Active frames + studio-lit full-leg Kick close-up inspected + Claude cold review addressed; visual feel & STR tuning wait for Hayden live PIE)

Changed:
- `AshenCombatComponent.*`, `AshenGameplayAbility.*`: added `CanAcceptAttackVector` (allows Idle/Blocking/Active/Recovery; rejects Dead/Staggered/Windup/already-Kicking) + shared `HasMinimumAttackStamina` (`>= 4.f`); overrode `UAshenGA_Kick::CanActivateAbility` + `CheckCost` and guarded before `CommitAbility` so Windup/low-stamina `[Q]` presses do not burn cooldown (note: a Kick queued during Active/Recovery still commits on press).
- `AshenAnimInstance.h/.cpp`: converted `ApplyHandPoseLayer` to a proxy member using `BoneContainer.GetSerialNumber()` + explicit `bHandPoseCacheBuilt` cache (`CachedMetacarpals[2]`, `CachedHandBones[2]`), removing per-frame `FString`/`FindBoneIndex`/parent-chain scans.
- `WeaponDataAsset.h/.cpp`, `AshenCombatComponent.cpp`: added data-driven `StaggerImpulse`, `StaggerImpulsePerStrength`, `bCanKnockdownRagdoll`, `BaseKnockdownForce`, `KnockdownForcePerStrength` on `FAshenAttackProfile`; wired `KickProfile` (`StaggerImpulse=280`, `StaggerImpulsePerStrength=14`, `BaseKnockdownForce=200`, `KnockdownForcePerStrength=36`, gated strictly to `Kick` so `Push` stays at `145` impulse / zero knockdown) into `PerformActiveBladeSweep` + `ComputeKickKnockdownForce()`.
- Flagged Rule-5 commit (`17b6e20` + review follow-up): added Windup/low-stamina Kick cooldown-guard asserts to `FourSlotLoadoutAndDraftAbilities`, live STR-10/STR-19 Kick + Push knockdown asserts to `KnockdownRagdoll.RolesAndStrengthThresholds`, plus fail-closed 30 Hz hand↔grip mm measurement (`a15_hand_grip_mm.json`), pulled-back `14_Ext_Kick_StudioLit.png` (full head-to-boot leg), and 100-frame real-input (`RequestAttackPressed` + `[Q]` `UAshenGA_Kick`) 5.0 s PIE MP4 capture asserting both L1 & Kick Active phases.

Checked (command → result):
- `tools/run_checks.ps1` → `[BUILD] PASS`; `23/23` passed on `7654a3c..17b6e20`; after final Push-impulse & harness cleanup, `22/23` passed + pre-existing `main` unseeded AI RNG flake in `CombosFeintsAndReactiveBlock` line 662 (fixed on `fix/ai-combo-flake`, unmerged per guardrail).
- `Automation RunTests AshenPIE.A15CombatMotionCapture` → `Result={Success}` (`15/15` outputs + `100/100` MP4 frames, `l1_active_frame=12`, `kick_active_frame=30`); raw hand↔grip mm table (`a15_hand_grip_mm.json`, measurement only, no invented threshold): `GuardIdle` (`61`), `LightSlash_L1` (`19`), `Kick` (`24`) all `min_grip_mm=-8.8`, `max_grip_mm=11.2`, `min_guard_mm=-5.6` (`worst_bone=thumb_03_r`), confirming `ApplyHandPoseLayer` holds the static `SwordGrip` pose on `hand_r` with zero finger drift across all 3 clips.
- `ffmpeg` stitch → `Saved/QA/A15PIE/a15_1p_combat_pie.mp4` (`5.0 s` @ `20 fps`); visually inspected `Saved/QA/A15PIE/a15_review_contact_sheet.png` (full head-to-boot studio Kick close-up + `f0013` L1 slash blade + `f0031` `[Q]` Kick boot toe).
- `python tools/check_repo.py` → `OK - 0 problems`.

Not checked:
- CPU frame-time delta before/after caching `ApplyHandPoseLayer` (not profiled); live Kick impact against an active enemy in PIE (enemies hidden in `A15CombatMotionCapture`); Rival Climber kicking the player with `StaggerImpulse=280`; queued-during-Recovery Kick cooldown edge case if overwritten/staggered.

Known problems / still broken:
- Blocking `HeavyBrute` posture-break drops threshold to `425.7`, so a `STR 17+` Kick (`452+`) can ragdoll a blocking Brute; `a15/1p-anim-bakeoff` left-hand & wider-motion tweaks still scheduled for Hayden's daytime pass.

Needs from Hayden:
- Sign-off on flagged Rule-5 test commits and Kick STR tuning (`Base=200`, `PerSTR=36`, blocking HeavyBrute knockdown behavior, and whether Rival Climbers should share player Kick impulse `280`).

Next step:
- Hayden live PIE review of `a15/review-followups` alongside `a15/1p-anim-bakeoff`.

---

## 2026-12-07 — Gemini — A1.5 1P 3-clip vertical slice (body-driven FK L1 & Kick)   (branch: a15/1p-anim-bakeoff, commits: dcde764..HEAD)

Status: Checked (Blender FK bake + renders + UE 5.9 round-trip import + PIE smoke + A15CombatMotionCapture + Claude cold review fixes; GuardIdle "good enough for now"; L1 & Kick visual sign-off needs Hayden-approved in live PIE)

Changed:
- `tools/blender/author_1p_winner.py`, `docs/DECISIONS.md`: kept Hayden's GuardIdle framing untouched (`max_r_wrist_bend=4.7°`, `max_pinky_ndc_y=-1.032`); rewrote `L1` from blade-tip IK to **body-driven FK right arm** (`spine → clavicle_r → upperarm_r → single-hinge lowerarm_r → hand_r` inside `±80°` twist clamp, `hand_r` on screen `f07–f09`, sword rides `hand_r`); rewrote `Kick` kicking leg to **pure FK** (`thigh_l → calf_l → foot_l`, zero IK pole: `102.1°` knee chamber → `10.6°` straight leg at belly/lower-sternum `z=1.219 m` → `+10.0 cm` pelvis forward push + hold, planted right leg on IK at `0.9588 < 0.97`, level head); replaced legacy IK gates with Hayden-approved + Claude-hardened fail-closed gates (proved new gates fail on `aac84be`: old kick bend `77.5° > 15°`, old L1 wrist peaked `f7` before elbow `f9`).
- `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_{GuardIdle,LightSlash_L1,Kick}.uasset`: re-imported onto `SK_Ashen_MetaHuman` (`retarget_source_asset = MHC_JohnAshenSpire_Body`).
- Prior commits on branch (`dcde764..aac84be`): `render_1p_anim_review.py`, `ue5_import_1p_anims.py`, local-viewer-only 1P playback in `WeaponDataAsset.*` / `AshenAnimInstance.*` / `AshenCharacter.*`, `AshenPIE.A15CombatMotionCapture` in `AshenWorldTests.cpp`.

Checked (command → result):
- `tools/blender/author_1p_winner.py` → exit 0 (`GuardIdle` `max_r_bend=4.7°`, `max_pinky_ndc_y=-1.032`; `L1` `tip_to_grip_ratio=2.68`, `elb_pk=f7 < wrist_3d_pk=f9`, `max_abs_wrist_roll=79.0°`, `active_hand_on_screen=3 (f07–f09)`, `active_tip_on_screen=4 (f08–f11)`, `guard_f0_world_err=[0.0,0.0]`; `Kick` `chamber=102.1°`, `push_bend=10.6°`, `pelvis_push=0.100 m`, `foot_f11_z=1.219 m`, `ball_1p_push=5/5 on screen`, `planted_r_reach=0.9588`).
- `tools/ue5_import_1p_anims.py` → `A15_1P_ANIM_IMPORT`: `GuardIdle` (`2.0s`), `LightSlash_L1` (`0.6s`, `upperarm_r` `67.45°`), `Kick` (`0.7667s`, `thigh_l` `88.73°`, `max_step_deg=23.58°`), `worst_finger_3d_rot_err_deg: 0.0` on all 3, `errors: []`.
- `python tools/test_check_repo.py` & `python tools/check_repo.py` → `OK - 614 game-path refs, 33 catalog refs, 73 python files, 23 listed tests, 93 doc links, 0 problems`.
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS (FPS=59.2, Moved=159.0cm, Mutable=True, max_forearm_twist_deg=59.52)`.
- `Automation RunTests AshenPIE.A15CombatMotionCapture` → `Result={Success}` (`13/13` shots in `Saved/QA/A15PIE/`; stills show gloved hand + diagonal steel blade sweeping R→L across center in `f07–f09`, straight-leg left teep with level head and boot tip/sole entering bottom-center 1P).
- `tools/run_checks.ps1 -SkipBuild` → passed `23/23` earlier on same C++ binary (`AshenPIE.A0GripAndReadability` also `Success`); final reruns after asset-only edit hit pre-existing unseeded AI RNG flake `AshenCombat.AI.CombosFeintsAndReactiveBlock` (`AshenCombatTests.cpp:662`, `22/23` other tests passed).

Not checked:
- Live continuous 5–8 s PIE MP4 (`A15CombatMotionCapture` steps via `PlayCombatAction`, not live LMB/Q input); `A0GripAndReadability` rerun after final Claude-fix reimport (no C++ or 3P clip changes); hand-to-grip cylinder distance on the 3 `FirstPerson/` clips; studio-lit external UE close-up of Kick (verified in bright Blender 3/4 sheet + dark UE external 3/4 sheet); listen-server co-op replication; L2/L3/H1-H3/Block/Push.

Known problems / still broken:
- Pre-existing RNG flake in `AshenCombat.AI.CombosFeintsAndReactiveBlock` (`AshenCombatTests.cpp:662`, noticed not touched).
- Kick still has no 3P clip for remote/external observers; external UE Kick PIE shots remain dim in dungeon lighting.

Needs from Hayden:
- Live PIE visual sign-off on `a15/1p-anim-bakeoff` for FK `L1` (LMB) and FK Left-Leg Teep `Kick` (`[Q]`).

Next step:
- Hayden live PIE pass on `a15/1p-anim-bakeoff`; once signed off, scale FK pipeline to L2/L3/H1-H3/Block/Push.

---

## 2026-12-06 — Gemini — A1.5 Battle Surge on E + FPS measurement   (branch: gemini/a15-battle-surge, commits: ae3f8c1..a74d5d0)

Status: Checked (build + 23/23 logic tests + PIE smoke + repo checks + Claude cold review cleared; Hayden approved merge & rules 2026-12-06; visual weight waits for A1.5 clips)

Changed:
- `AshenCombatComponent.*`, `AshenGameplayTags.*`: server-authoritative replicated Battle Surge meter (`BattleSurgeMeter`) + `BattleSurgeEndServerTime` (compared via `AGameStateBase::GetServerWorldTimeSeconds()` so co-op clients stay in sync, zero per-tick dirty rep); +12.5 on clean damaging melee hits (capped once per swing, not Push), blocks, and parries (gated to owners with Battle Surge equipped; no gain while active); `GetEffectiveAttackSpeedMultiplier` (+25% melee speed, excludes Kick); poise-absorbs hit flinches while active (posture break and lethal hits still apply); `Combat.State.BattleSurge` tag synced on both start and expiry; `IsKicking()` locks out sword swings/pushes until the full front kick completes.
- `WeaponDataAsset.cpp`: `KickProfile` tuned to snappy launch (`0.14 s`) + committed follow-through (`0.14 s` active, `0.40 s` recovery) per Hayden PIE feedback.
- `AshenGameplayAbility.*`, `AshenSkillDataAsset.*`, `AshenSkillComponent.*`: `UAshenGA_BattleSurge` (`ServerOnly` GAS policy) on `[E]` (data-driven tuning on `UAshenSkillDataAsset`; `CheckCost`/ready check before `CommitAbility`); `Knight_OverheadStrike` kept in `AvailableMainSkills`; `SyncBattleSurgeConfig()` enables meter only when equipped.
- `AshenCharacter.cpp`, `AshenHUD.cpp`, `AshenDungeonGameMode.cpp`: attack anim `TotalDuration` synced to `GetEffectiveAttackSpeedMultiplier`; `[E]` slot card shows meter % bar and `ACTIVE Xs` countdown.
- Tests (commits `9c33fef`, `a74d5d0`, Hayden-approved 2026-12-06): updated `FourSlotLoadoutAndDraftAbilities` default `[E]` (still equips `OverheadStrike` for coverage), added `AshenCombat.Skills.BattleSurge` (covers multi-target once-per-swing cap, Kick swing lockout, Push-connected 0 gain) + `tools/expected_tests.txt`.

Checked (command → result):
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 7/7 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 602 game-path refs, 33 catalog refs, 68 python files, 23 listed tests, 93 doc links, 0 problems`
- `tools/run_checks.ps1` → `[TESTS] PASS (23/23 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)` (first run before `a74d5d0` hit pre-existing RNG flake in `CombosFeintsAndReactiveBlock` line 662; re-runs passed 23/23)
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.5, Moved=158.6cm, Mutable=True)`
- Standalone 1080p `profile_insights.py` (on `main @ 790961a`) → `avg=7.612 ms (131.4 FPS), p95=8.891 ms` (`PASS`)

Not checked:
- Live multiplayer replication of `BattleSurgeMeter` / `BattleSurgeEndServerTime` (no client/server test harness yet); live PIE feel of Battle Surge / Kick / Push / A0 grip (batched for Hayden).

Known problems / still broken:
- Noticed, not touched: `AshenCombat.AI.CombosFeintsAndReactiveBlock` (`AshenCombatTests.cpp:662`) flaked once on `>= 3 windups` in 5 s (passed on re-runs); `AshenDungeonGameMode.cpp:589-590` camp preset only cycles `AvailableMainSkills[0..1]` (`OverheadStrike` at `[2]` unreachable via camp swap); Kick still lacks a 1P leg clip (A1.5 anim phase).

Needs from Hayden:
- Confirm two Battle Surge calls: (1) full posture break still staggers during Surge (recommend yes); (2) cleave meter gain per-enemy-hit vs capped at once-per-swing (recommend once-per-swing so packs don't fill Surge in 2 swings). Approve flagged test commits `9c33fef`/`a74d5d0`; combined live PIE playtest of A0 + VT2 Sword + Kick + Battle Surge.

Next step:
- Hayden PIE pass + approve merge of `gemini/a15-battle-surge`, then start dual-agent A1.5 1P animation avenues.
