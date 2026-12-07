# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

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
- PIE smoke FPS 48.2 vs 68.9 last run (threshold 45); capped 1h measurement next.
- Cold-review follow-ups (Should-fix, non-blocking): `UAshenGA_Kick` commits cooldown before checking combat readiness/stamina; `ApplyHandPoseLayer` scans all bones + string-maps `_l`→`_r` per frame.
- Kept per Hayden: shield mesh, `build_knight_shield.py`, `shield_*` sockets, `ShieldGrip` pose, `MS_Ashen_ShieldBash`.

Needs from Hayden:
- Flagged commits `bdf3d86`, `5d97419`, and `07c20f4` all Hayden-approved 2026-12-06. Live PIE check batched after Battle Surge.

Next step:
- Land unified branch on `main`, run 1-hour FPS measurement, then implement Battle Surge on E.

---

## 2026-12-06 — Claude — A0 grip, poses and look-down in UE   (branch: claude/scope-cut-milestone-a, commits: c8424d2..26c72a1)

Status: Checked (mechanical + PIE checks + Gemini cold review cleared); visual result needs Hayden-approved in live PIE

Changed:
- `tools/ue5_import_hand_poses.py`, `ue5_import_arming_sword.py`, `socket_contract.json`: poses, sword, socket from Blender grip.
- `AshenAnimInstance.*`: hands copy the pose anims (new `OffhandReady`); curl table + contact solve deleted.
- `AshenCharacter.*`: player = arming sword, free off-hand, no shield; 1P camera blends to the eye point at 30–60° down.
- Tests (commit `5d97419`, Hayden-approved 2026-12-06; `07c20f4` socket contract Hayden-approved 2026-12-06): shield asserts off the player; A0 adds `06_1P_LookDown60` + neck-off-screen check.

Checked (command → result):
- `ue5_import_hand_poses.py` → worst bone-angle error 0.24° (wrong-pose control: 29 bones flagged)
- `tools/run_checks.ps1` → `[TESTS] PASS (22/22 logic tests succeeded, ... 0 automation warnings/errors)`
- `AshenPIE.A0GripAndReadability` → `Result={Success}`, shots 8/8, self_test 1cm=9.7mm / 9cm=-19.5mm, lookdown bones on screen: none
- `tools/run_pie_verify.ps1` → `PASS — Live-PIE smoke thresholds met (FPS=68.9, Moved=157.6cm, Mutable=True)`
- `python tools/check_repo.py` → `OK - 608 game-path refs, 33 catalog refs, 68 python files, 22 listed tests, 0 problems`

Not checked:
- Left-hand mirroring and fist/relaxed poses seen in-game (no still covers them); feel of the look-down blend in motion; no MP4.

Known problems / still broken:
- 1P mid-swing shot shows no sword or hands; thumb_03_r −8.8 mm into grip (clipping accepted); enemies keep shields (removed in `claude/remove-shield`).
- Noticed, not touched: scabbard holds the longsword; game target fails on editor-only test calls (`AshenCombatTests.cpp` 1369/1471).

Needs from Hayden:
- Live PIE look at grip, off-hand, look-down (batched after Battle Surge).

Next step:
- Merged into `claude/remove-shield` → `main`.

---

## 2026-12-06 — Claude — Doc consolidation per Hayden's answers   (branch: docs/consolidate, commits: f7fd8f5..baf9d8c)

Status: Checked (repo checks + Gemini cold review cleared)

Changed:
- `docs/DECISIONS.md` (new): absorbs SCOPE_DECISIONS, ROADMAP "Decisions" block, systems-design decision log + open questions; old files/blocks deleted.
- `docs/GAME_SYSTEMS_DESIGN.md` → `docs/vision/` (frozen vision; gains 10-stat model + 3-track progression from DESIGN_BIBLE §3–4).
- `DESIGN_BIBLE.md` / `WORLD_BIBLE.md`: deduped; church never knew the First Ascendant multiclassed; home/camp builder = future nice-to-have.
- `docs/ART_DIRECTION.md` (new) ← ASSET_SPEC + COLOR_VALUE_BIBLE; TECH_BLUEPRINT facts + export gotchas → `CODEBASE_MAP.md` (UE 5.9, no drive paths).
- Deleted `docs/proposals/` (LFS + locking kept as ROADMAP Infra #3), devlog archive, `docs/archive/agents_v1/`.
- `README.md` = single doc index; `AGENTS.md` v2.4 rule 10 (agents own docs; design choices raised to Hayden in chat); 2 stale `Source/` comments.
- `tools/check_repo.py` + self-test: new `doc-link` rule (judge change, Hayden-approved #8).
- `docs/DEVLOG.md`: trimmed to 3 entries; the dropped entry's open FPS-trend task moved to ROADMAP Process.

Checked (command → result):
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 7/7 planted violations caught by exactly their rule` (failed with `planted 'doc-link': exit 0` before the rule existed)
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 80 doc links, 0 problems`
- `git grep` for the deleted doc names → hits only in this devlog's history entries.

Not checked:
- UE build (2 C++ comment-only edits); CI run (`git push` is outside the build allowlist); that no design fact was lost in merges — Reviewer should diff old vs. new.

Known problems / still broken:
- `DECISIONS.md` is ~200 lines (a record, not a research/proposal doc, but over the 120-line target).

Needs from Hayden:
- Nothing — merged to `main` (`dc795d8`).

Next step:
- Unify with `claude/remove-shield`.
