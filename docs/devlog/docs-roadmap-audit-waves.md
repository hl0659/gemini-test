## 2026-12-15 — Claude (for John) — Roadmap: audit fix waves   (branch: docs/roadmap-audit-waves, commits: 664ae71..HEAD)

Status: Checked

Changed:
- docs/ROADMAP.md: new "Audit fix waves" section (Hayden-approved 2026-12-15) ahead of the two-lane list: Wave 1
  (goblin locomotion floatiness, player 1P single-frame pops, combat SFX presence + troll/fireball audio, Notch B VFX
  blockers), Wave 2 (goblin attacks facing the player, Highland Troll rebuild through C3, Climber 3P attacks/locomotion),
  then footsteps / remaining VFX-SFX and audio routing / ragdoll and 1P polish. C6 and A5 now say they wait behind
  Waves 1–2. Each fix is its own gated branch (weight metrics included) before a Review Build.

Checked (command → result):
- python tools/check_repo.py → `[CHECK_REPO] OK - 868 game-path refs, 34 catalog refs, 108 python files, 43 listed tests, 114 doc links, 184 codebase-map refs, 0 problems`
- tools/run_checks.ps1 -Logic → `[BUILD] PASS`; `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`

Not checked:
- Nothing visual; docs-only change.

Known problems / still broken:
- None from this branch.

Needs from Hayden:
- Merge approval only (content is his 2026-12-15 call).

Next step:
- John assigns Wave 1 branches.
