## 2026-12-15 — Claude (Builder) — Goblin melee ignores allies   (branch: fix/goblin-melee-allies)

Status: Checked

Changed:
- Source/AshenCombat/Private/AshenCombatComponent.cpp: `PerformActiveBladeSweep` (the only melee hit path; sole caller is the Active-phase tick) skips targets when attacker and target are both non-rival `AAshenEnemyCharacter`. Player still hit; player still hits enemies. No existing team check existed in AshenCombat, so this is the one new check. Spells/fireballs/splash are not on this path and are untouched.
- Source/AshenCombat/Private/Tests/AshenCombatTests.cpp: new `AshenCombat.Combat.EnemyMeleeSkipsAllies` (swarmer swing overlapping a packmate and the player).
- tools/expected_tests.txt: +1 name (new coverage, not a weakening; no Rule-5 tag).

Checked (command → result):
- `run_checks.ps1 -TestFilter AshenCombat.Combat.EnemyMeleeSkipsAllies` WITHOUT fix → `FAIL (Failed=1)`; only "Swing deals no damage to the overlapped packmate" failed (player-damaged assertion passed).
- `run_checks.ps1 -Logic` WITH fix → `[TESTS] PASS (39/39 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`

Not checked:
- Render tests / packaged goblin pack in live PIE; shaman friendly fire (deferred to Hayden).

Known problems / still broken:
- Rival Climbers (bIsRivalClimber) are deliberately not filtered, so rival-vs-goblin and rival-vs-rival melee is unchanged.

Needs from Hayden: nothing

Next step:
- Kael gates the branch.
