## 2026-12-14 — Claude — Make CODEBASE_MAP.md true (Code lane C1)   (branch: docs/codebase-map-fix, commits: 5a18668..HEAD)

Status: Checked

Changed:
- tools/check_repo.py + tools/test_check_repo.py: `codebase-map` rule (backticked repo and `/Game` paths in the map exist; every `Source/*/Public/*.h` is named) + 3 planted cases. `[RULE-5 REVIEW]` commit 5a18668.
- docs/CODEBASE_MAP.md: removed 9 lines (tools deleted in 896aea7), reworded 11 dead refs, added 21 lines (18 unlisted headers, AshenEnemyAnimBuilder/AI builder, Coop + VT2 test files), test counts now point at `tools/expected_tests.txt` (36) / `tools/expected_render_tests.txt` (7); 8 AshenCapture/AshenAudit tests are in neither list (51 defined). Corrected CombatComponent, EnemyCharacter, EnemyStateTree, CombatDirector, EnemyArchetype, AshenCharacter and audio/VFX/AI asset lines; LookDevRig line re-read, still true.

Checked (command → result):
- python tools/check_repo.py → `[CHECK_REPO] OK - 862 game-path refs, 34 catalog refs, 104 python files, 43 listed tests, 114 doc links, 176 codebase-map refs, 0 problems`
- python tools/test_check_repo.py → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 14/14 planted violations caught by exactly their rule`

Not checked:
- Bare asset names without a path (`SM_Gothic_*`) and non-path claims in §1b/§5: the rule only checks paths.
- Lines outside the spot-checked files (Skill/Gear/HUD/World): not re-read line by line. Unlisted tools/ scripts aren't required by the rule.

Known problems / still broken:
- Noticed, not touched: this worktree shows LFS pointer noise on Content/ and docs/concept files; not committed.

Needs from Hayden:
- nothing

Next step:
- Kael reviews 5a18668 (checker change) first, then the map diff.
