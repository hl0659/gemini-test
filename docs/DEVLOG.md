# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — Tier 1 Unattended Visual Harness (presets, raw metrics, pure-numpy SSIM)   (branch: infra/visual-harness-tier1, commits: 7225e1a..HEAD)

Status: Checked (9/9 self-tests + end-to-end DX12 real PIE capture + log `Result={Success}` verification + live missing-shot fail-closed probe + 23/23 logic tests + repo checks + Claude cold-review Blockers fixed; visual sign-off & golden-ref promotion require Hayden)

Changed:
- `Config/QA/visual_harness_presets.json`: data-driven shot manifest (`01_1P_Level_Drawn`, `02_1P_LookDown60_Drawn`, `03_1P_LookDown80_Drawn`, `04_Ext_Quarter_Studio`) for `/Game/Maps/L_DungeonGym`.
- `Source/AshenWorld/Private/Tests/AshenWorldTests.cpp` (flagged Rule-5 commit): added `AshenPIE.VisualHarnessTier1` real-PIE latent test (with controller/player timeout, non-null `InspectCam` guard, fail-closed `ComputeSignedCameraMeshClearance` return, 14/26 majority-ray inside-mesh signed clearance, and `upperarm_r -> hand_r` world + camera-local `atan2(Z,X)` angle with no invented arm threshold).
- `tools/visual_harness.py` & `tools/test_visual_harness.py`: wipes `output_dir` BEFORE UE launch AND verifies `Result={Success}` (0 `Result={Fail}`) in `visual_harness_tier1.log`; enforces `mutable_active == True`, `shots_missing == 0`, valid distinct `--ref-dir`, finite non-bool metrics, pure-numpy separable 11×11 Gaussian (`sigma=1.5`) perceptual SSIM, aspect-preserving before|after contact sheet, and one-page Markdown report.

Checked (command → result):
- `python tools/test_visual_harness.py` → `[VISUAL_HARNESS_TESTS] OK - 9/9 checks passed (ssim_same=1.0000, ssim_noisy=0.2831, all fail-closed traps caught)`
- `python tools/visual_harness.py --run-ue` → `[VISUAL_HARNESS] Checked - 4 presets graded, flags=0` (`Mutable=True`, inner client viewport `1274x682`; `LookDown80` raw `arm_vs_cam=+53.9 deg`, `clearance=21.20 cm`; visually inspected by Gemini & Claude)
- Live missing-shot probe (deleted `03_1P_LookDown80_Drawn.png` in temp copy) → `MISSING_SHOT_RC=1` (`[VISUAL_HARNESS] FAIL (1 error(s)): Missing or empty preset shot`)
- `.\tools\run_checks.ps1` → `[TESTS] PASS (23/23)` & `python tools/check_repo.py` → `[CHECK_REPO] OK`

Not checked:
- Hayden-approved golden reference baseline comparison (no references promoted yet); fixed-exposure/pause lock against Lumen/TSR torch flicker across two separate PIE runs; widening `expected_tests.txt` to include `AshenPIE.*`; `test_visual_harness.py` is not yet wired into `run_checks.ps1`.

Known problems / still broken:
- Inner PIE window client area captures at `1274x682` (varies by DPI/window chrome vs requested `1280x720`); `04_Ext_Quarter_Studio` fill light is dim and sword/guard pose needs Hayden's PIE look; `AshenPIE.VisualHarnessTier1` sits outside `expected_tests.txt` until Task 2 lands.

Needs from Hayden:
- Approve flagged test commits (`AshenWorldTests.cpp`), choose golden-diff SSIM tolerance (placeholder `0.95`), and confirm adding `AshenPIE.VisualHarnessTier1` to `tools/expected_render_tests.txt` after Task 2 merges.

Next step:
- Hold `infra/visual-harness-tier1` unmerged for Hayden's morning sign-off.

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
