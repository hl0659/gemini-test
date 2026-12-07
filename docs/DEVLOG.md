# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-06 — Gemini — A1.5 1P 3-clip vertical slice bake-off & UE 5.9 integration   (branch: a15/1p-anim-bakeoff, commits: dcde764..HEAD)

Status: Checked (Blender renders + UE 5.9 round-trip import + 23/23 logic tests + PIE smoke + A0GripAndReadability + Claude cold review fixes; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `tools/blender/author_1p_avenue_a.py`, `author_1p_winner.py`, `render_1p_anim_review.py`, `author_1p_avenue_b.py`: dual-agent 1P bake-off → Hybrid Winner v3 incorporating Hayden's PIE feedback (2026-12-07): (1) GuardIdle right sword hand pulled back ~8 cm (`4.7°` straight wrist, `thumb/index/middle` in frame, `pinky_02_r` `<= -1.032` NDC across all 61 frames), left off-hand pulled back ~5 cm with thumb-up ridge (`10.8°` bend); (2) L1 re-authored from a blade-tip downward-diagonal chop arc (post-IK solved bone gate: `max_grip_fwd=0.386 m`, solved blade tip on-screen `f07–f09` moving monotonically left & down); (3) Left-leg Teep Kick (`0.767 s` clip synced via play-rate to `0.18 / 0.12 / 0.45 = 0.75 s` knee-lift → horizontal push → weighted hold → retract); fixed IK straight-leg bend-plane singularity (`plane_n = bend_dir.cross(d_hat)`), added `l_foot_pitch_deg` + `pelvis_pitch_deg` + quaternion hemisphere continuity (`q.dot(prev_q) >= 0`).
- `tools/ue5_import_1p_anims.py`, `Content/Art/Animations/JohnAshenSpire/FirstPerson/*`, `docs/ASSET_SOURCES.md`: fail-closed UE 5.9 import onto `SK_Ashen_MetaHuman` with `retarget_source_asset = MHC_JohnAshenSpire_Body`, full-3D finger check vs `A_John_Grip_ArmingSword`, and UE-side anti-knee-spin step gate on `thigh_l`.
- `WeaponDataAsset.*`, `AshenAnimInstance.*`, `AshenCharacter.*`, `AshenWorldTests.cpp`: local-viewer-only (`IsLocalFirstPersonViewer()`, requiring local `APlayerController`) 1P playback for `GuardIdle` (cached), `L1` (`0.03s` blend-in), and `Kick` (`KickProfile` updated to Hayden-approved `0.18 / 0.12 / 0.45 = 0.75 s` + Active camera punch); yields 1P IK & `WeaponClearance` during authored 1P clips; cached `spine_02+` upper-body walk layering; added `AshenPIE.A15CombatMotionCapture` (13 real-game-light 1P + full-body lit external 3/4 PIE frames in `Saved/QA/A15PIE/`).

Checked (command → result):
- `tools/blender/author_1p_winner.py` → exit 0 (`GuardIdle` `max_r_bend=4.7°`, `max_pinky_ndc_y=-1.032`; `L1` solved `max_grip_fwd=0.386 m`, tip on screen `f07–f09`; `Kick` `reach=0.951`, `thigh_l_max=121.7°`, `thigh_l_step=24.4°`, `hold_drift=0.0168 m`).
- `tools/ue5_import_1p_anims.py` → `A15_1P_ANIM_IMPORT`: `GuardIdle` (`2.0s`, `hand_r` `2.2°`), `LightSlash_L1` (`0.6s`, `upperarm_r` `118.93°`), `Kick` (`0.7667s`, `thigh_l` `121.42°`, `max_step_deg: 23.31°`), `worst_finger_3d_rot_err_deg: 0.0` on all 3, `errors: []`.
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 7/7 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 614 game-path refs, 33 catalog refs, 73 python files, 23 listed tests, 93 doc links, 0 problems`
- `tools/run_checks.ps1` → `[TESTS] PASS (23/23 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.4, Moved=160.3cm, Mutable=True)`
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}` (`Idle_Mid`: `blade_lean_inward=0 (dx=0.111)`, `OffHand=(0.20,0.91,on=1)`; `LookDown60`: 0 neck/head bones on screen).
- `Automation RunTests AshenPIE.A15CombatMotionCapture` → `Result={Success}` (`13/13` PIE shots saved to `Saved/QA/A15PIE/`; visual inspection of stills only — not a visual pass: GuardIdle shows ~3 right fingers + thumb/crossguard and pulled-back left off-hand; L1 shows diagonal blade crossing upper/mid frame in `f06–f08` then exiting bottom-left `f09–f10` in dark silhouette under dungeon torchlight; external 3/4 Kick shows full-body left-knee chamber, chest-height horizontal push, and hold with no visible knee twist; 1P Kick shows boot top rising at bottom-center on push/hold).

Not checked:
- Hand-to-grip cylinder distance on the 3 `FirstPerson/` clips (`A0GripAndReadability` audits only the 8 3P `A_John_Combat_*` slots); automated external-view idle swap assertion (deferred to separate flagged test commit per Rule 5); 1P gambeson clipping with `WeaponClearanceBulk = 0`; live continuous 5–8 s PIE MP4 (deterministic posed PIE stills + Blender 30 fps MP4s only; `A15CombatMotionCapture` steps via `PlayCombatAction` rather than live LMB/Q input); walking upper-body blend in PIE; listen-server co-op replication; L2/L3/H1-H3/Block/Push (still on pre-A1.5 clips).

Known problems / still broken:
- Kick still has no 3P clip for remote/external observers (unchanged from pre-branch).
- In `06_1P_LookDown60_GameLight.png`, sleeves fill left/right edges, collar laces sit centered at bottom, and feet are below bottom edge (0 neck/head bones on screen).
- Noticed, not touched: `tools/peer_claude.ps1 -Mode build` stalls in non-interactive `-p` runs (`-Mode consult` and `-Mode review` work reliably); `claude auth status` reports `planTier: "pro"` on `haydenjlogan@gmail.com` even though Hayden expected Max through Dec 8.

Needs from Hayden:
- Live PIE sign-off on `a15/1p-anim-bakeoff` (`GuardIdle` 3-finger framing + pulled-back off-hand, `L1` downward-diagonal chop, `[Q]` Left-Leg Teep knee-lift → push → weighted hold) + go/no-go to scale this pipeline to L2/L3/H1-H3/Block/Push.

Next step:
- Hayden live PIE pass on `a15/1p-anim-bakeoff`.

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

---

## 2026-12-06 — Claude — Remove the shield (Milestone A)   (branch: claude/remove-shield, commits: bd600ec..bdf3d86 + merge main)

Status: Checked (build + logic tests + PIE smoke + Gemini cold review cleared); feel of H1 sweep / Push / Kick batched for Hayden PIE after Battle Surge

Changed:
- `WeaponDataAsset.*`, `AshenCombatComponent.*`: VT2 Sword moveset (Hayden): H1 heavy sweep; Push = shove from the
  sword guard (`ShieldBash` vector → `Push`); Push-Attack a blockable stab; `bIgnoresShield` → `bUnblockable` (spells only).
- `AshenGameplayAbility.*`, `AshenSkillDataAsset.cpp`, HUD: `UAshenGA_Kick` on Q runs `KickProfile`; Shield Charge deleted.
- `AshenCharacter.*`, `AshenEnemyCharacter.*`: shield mesh comps, `bEquipShield`, 1P shield-orientation code deleted.
- Tests (commit `bdf3d86`, Hayden-approved 2026-12-06): new asserts for H1/Push/Kick; shield asserts removed; `WhiteLightShieldGlovesAudit` deleted.
- Merged `origin/main` (`dc795d8`): reconciled consolidated docs (`DECISIONS.md`, `ROADMAP.md`, `AGENTS.md` v2.4), removed resurrected `SCOPE_DECISIONS.md` / `DEVLOG_ARCHIVE.md` / `CLAUDE_NOTE_1P_GRIP_PRESENTATION.md`, updated 8 stale `SCOPE_DECISIONS.md` refs.

Checked (command → result):
- `tools/run_checks.ps1` → `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `PASS — Live-PIE smoke thresholds met (FPS=48.2, Moved=176.7cm, Mutable=True)`
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}`, `shots=8/8`
- `python tools/check_repo.py` → `OK - 601 game-path refs, 33 catalog refs, 68 python files, 22 listed tests, 0 problems`

Not checked:
- Kick/Push/H1 feel in live PIE (deferred per Hayden until Battle Surge lands); `WhiteLightCharacterAudit` (edited, not run); commits not built one by one.

Known problems / still broken:
- Kick has no animation (player plays nothing; A1.5 needs one leg clip). Push uses the old shield-bash clip (Attack_02).
- PIE smoke FPS 48.2 vs 68.9 last run (threshold 45); diagnosed on `main @ 790961a` (Standalone 131.4 FPS; smoke averages 5 screenshot stalls + 2 Mutable swaps into 115 ticks).
- Cold-review follow-ups (Should-fix, non-blocking): `UAshenGA_Kick` commits cooldown before checking combat readiness/stamina; `ApplyHandPoseLayer` scans all bones + string-maps `_l`→`_r` per frame.
- Kept per Hayden: shield mesh, `build_knight_shield.py`, `shield_*` sockets, `ShieldGrip` pose, `MS_Ashen_ShieldBash`.

Needs from Hayden:
- Flagged commits `bdf3d86`, `5d97419`, and `07c20f4` all Hayden-approved 2026-12-06. Live PIE check batched after Battle Surge.

Next step:
- Landed on `main` (`790961a`).
