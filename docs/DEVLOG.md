# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini + Claude — Overnight queue merges & Hayden design calls   (branch: main, merges: 6 branches)

Status: Checked (all 6 Hayden-approved branches merged to `main`, `tools/run_pie_verify.ps1` retired, `AshenPIE.VisualHarnessTier1` added to `tools/expected_render_tests.txt`, full integrated `-All` + Python/PowerShell self-tests green; visual branches `a0/lookdown-collar`, `a3/gore-hitbone`, `a15/1p-anim-bakeoff`, `a15/review-followups` held unmerged for live PIE / 1P anim pass)

Changed:
- Merged Hayden-approved branches: `docs/overnight-notes`, `fix/ai-combo-flake` (deterministic `FRandomStream` duel AI), `infra/logic-render-split` (`run_checks.ps1 -Logic/-Render/-All` + `CheckVerify.ps1` + `test_run_checks.ps1` + dual-manifest `check_repo.py`), `a2/combat-director` (`docs/research/RPG_PARTY_AI_DESIGN.md` + server-only `UAshenCombatDirectorSubsystem` + `UAshenEnemyArchetype` + 120 s soak test, unwired), `b1/dungeon-mission-graph` (`tools/dungeon/mission_graph.py` + `test_mission_graph.py`), and `infra/visual-harness-tier1` (`Config/QA/visual_harness_presets.json`, `AshenPIE.VisualHarnessTier1`, `tools/visual_harness.py`, `tools/test_visual_harness.py`).
- Retired `tools/run_pie_verify.ps1` (Hayden-approved 2026-12-07) and added `AshenPIE.VisualHarnessTier1` to `tools/expected_render_tests.txt` (`3/3` render gates).
- `docs/DECISIONS.md` & `docs/ROADMAP.md` & `docs/CODEBASE_MAP.md`: logged Hayden's 2026-12-07 calls (RPG Party AI `SquadBudget` + off-screen audio/windup + shared scaled co-op encounter budget + broken goblin 50/50 coin flip; full head/limb dismemberment with explicit hit bone winning over Overhead; dual progression+shortcut lever-gates; A1.5 slash cock-back & 1P kick visibility; well-lit visual harness test room; ticked Infra #2).

Checked (command → result):
- `.\tools\test_run_checks.ps1` → `[RUN_CHECKS_SELFTEST] OK - 6/6 planted failures caught, 2/2 manifests valid`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 9/9 planted violations caught by exactly their rule`
- `python tools/dungeon/test_mission_graph.py` → `[MISSION_GRAPH_TESTS] OK - 10/10 planted defects caught, 500/500 seeds valid`
- `python tools/test_visual_harness.py` → `[VISUAL_HARNESS_TESTS] OK - 9/9 checks passed`
- `python tools/check_repo.py` → `[CHECK_REPO] OK` (0 problems)
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `25/25 PASS`, Render `3/3 PASS`

Not checked:
- Held visual/PIE branches (`a0/lookdown-collar`, `a3/gore-hitbone`, `a15/1p-anim-bakeoff`, `a15/review-followups`) not merged yet; well-lit test room preset for Visual Harness not yet authored; real `NM_Client` multiplayer replication for `UAshenCombatDirectorSubsystem`.

Known problems / still broken:
- `a15/1p-anim-bakeoff` needs 1P animation pass (slash cock-back anticipation + longer arc, 1P kick raised into view, left-hand + wider motion); `VisualHarnessTier1` needs well-lit test room presets; `a3/gore-hitbone` needs explicit-hit-bone-wins tweak + bare-head/limb severing in A3.

Needs from Hayden:
- Pick next focus: 1P animation pass on `a15/1p-anim-bakeoff` or live PIE pass on `a0/lookdown-collar` / `a3/gore-hitbone`.

Next step:
- Continue Milestone A true next steps (A1.5 1P animation pass + A0/A3 PIE sign-off).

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
- Standalone 1080p `profile_insights.py` (on `main @ 790961a`) → `avg=7.612 ms (131.4 FPS), p95=8.891 ms` (`PASS`)

Not checked:
- Live multiplayer replication of `BattleSurgeMeter` / `BattleSurgeEndServerTime` (no client/server test harness yet); live PIE feel of Battle Surge / Kick / Push / A0 grip (batched for Hayden).

Known problems / still broken:
- Noticed, not touched: `AshenDungeonGameMode.cpp:589-590` camp preset only cycles `AvailableMainSkills[0..1]` (`OverheadStrike` at `[2]` unreachable via camp swap); Kick still lacks a 1P leg clip (A1.5 anim phase).

Needs from Hayden:
- Combined live PIE playtest of A0 + VT2 Sword + Kick + Battle Surge.

Next step:
- Merged to `main` (`5d249f1`).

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
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}`, `shots=8/8`
- `python tools/check_repo.py` → `OK - 601 game-path refs, 33 catalog refs, 68 python files, 22 listed tests, 0 problems`

Not checked:
- Kick/Push/H1 feel in live PIE (deferred per Hayden until Battle Surge lands); `WhiteLightCharacterAudit` (edited, not run); commits not built one by one.

Known problems / still broken:
- Kick has no animation (player plays nothing; A1.5 needs one leg clip). Push uses the old shield-bash clip (Attack_02).
- Kept per Hayden: shield mesh, `build_knight_shield.py`, `shield_*` sockets, `ShieldGrip` pose, `MS_Ashen_ShieldBash`.

Needs from Hayden:
- Flagged commits `bdf3d86`, `5d97419`, and `07c20f4` all Hayden-approved 2026-12-06. Live PIE check batched after Battle Surge.

Next step:
- Landed on `main` (`790961a`).
