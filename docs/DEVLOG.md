# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — Sculta/Hullyeah spike & OpenCode goblin wrapper   (branch: infra/wrong-systems-goblin-tooling, commits: 81bad28..HEAD)

Status: Checked (all CLI/repo/Sculta/Hullyeah checks passed; temporary UE showcase `/Game/Maps/L_WrongSystemsSpike` & `/Game/Test/WrongSystemsSpike/` cleaned up after Hayden's look)

Changed:
- `tools/goblin_opencode.ps1`: added headless OpenCode free-tier "work goblin" wrapper (`-Mode scout|draft`, UTF-8 stdin-piped to avoid non-TTY EOF hang, dynamic `%APPDATA%\npm` PATH lookup, default `opencode/deepseek-v4.1-flash-free`, fail-closed exit codes).
- `tools/pipeline/make_ucx.py`: added pure-Rust/WASM `hullyeah-3d` as default `--backend hullyeah` (`225 ms` vs `58.7 s` CoACD on `SM_Crypt_DoorArch_01.glb`, preserves part names & `MI_Ashen_*` materials, verified `convex_elems=16` in UE 5.9 Interchange); kept `--backend coacd` fallback.
- `tools/forma/build_kit_wallbay_400.forma`: nudged keystone box `at=(21, 0, 367)` / width `26` to fix non-manifold seam caught by `sculta 0.4.6` (`carved_stone_trim`, line 99).
- `docs/research/GENERATION_TOOLING_RESEARCH.md` & `docs/CODEBASE_MAP.md`: logged `Rootcause` watch-list (Milestone C/D), `Sculta 0.4.6`, `Hullyeah 0.4.0` UCX adoption (keeping Cycles `ashen-lookdev-bake` for hero/monster sculpts), and `tools/goblin_opencode.ps1`.

Checked (command → result):
- `sculta eval --strict --scene` sweep over `tools/forma/*.forma` → `SCULTA_SWEEP: PASS=23 FAIL=0`
- `python tools/pipeline/make_ucx.py --input ArtSource/Exports/CryptKit/SM_Crypt_DoorArch_01.glb --out <scratch>/test_make_ucx_hullyeah.glb` → `status: PASS`, `backend: hullyeah`, `ucx_hull_count: 16` (`MAKE_UCX_EXIT=0`)
- `.\tools\goblin_opencode.ps1 -Mode scout -Model opencode/big-pickle -Prompt "Reply with just the word PONG"` → `PONG` (`exit 0`); missing prompt → `ERROR: Provide either -Prompt or -PromptFile.` (`exit 1`)
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 605 game-path refs, 33 catalog refs, 72 python files, 28 listed tests, 97 doc links, 0 problems`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 9/9 planted violations caught by exactly their rule`

Not checked:
- Re-importing updated `build_kit_wallbay_400.forma` into UE 5.9 (`SM_Kit_WallBay_400`); `--backend coacd` regression run after lazy-import refactor; full `run_checks.ps1` (no C++/UE gameplay files modified).

Known problems / still broken:
- `build_crypt_portcullis.forma` takes ~36.8 s in `sculta 0.4.6` WASM (`WT=ok`); Hullyeah `voxel_remesh(res=96)` melts fine organic detail (do not use for monsters).

Needs from Hayden:
- Merge `infra/wrong-systems-goblin-tooling` when ready (or start next chat on Milestone A `A1.5` / live PIE sign-off).

Next step:
- Return to Milestone A (`A1.5` 1P animation pass + `a0/lookdown-collar` / `a3/gore-hitbone` PIE sign-off).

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
