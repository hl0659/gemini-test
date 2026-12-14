## 2026-12-14 — Claude (Builder) — Studio workflow docs   (branch: docs/studio-workflow, commits: 75ca9c4..HEAD)

Status: Checked (Kael + Tychus reviewed, review fixes in; workflow content Hayden-approved 2026-12-14)

Changed:
- `AGENTS.md`: v3.0 — named roles (Hayden/John/Kael/Tychus/Mira/Builders), Code + Art lanes, Gate-approved status,
  `dev` integration branch, collisions + fast lane rules, Tychus-first visual barrier, daily Review Build, Mira as
  critic, per-branch devlog, only John edits ROADMAP.
- `CLAUDE.md`, `README.md`: removed the retired `tools/peer_claude.ps1` pairing instructions; indexed `docs/devlog/`.
- `docs/ROADMAP.md`: rest of Milestone A as Code (C1–C6) and Art (V1–V4) lanes with owners; parallel + parked lists.
- `docs/DECISIONS.md`: Hayden 2026-12-14 — workflow approved, daily Review Builds, Ash Hound parked to Milestone C.
- `docs/devlog/README.md`: how per-branch entries work.
- Review fixes (Kael S1–S4/N1/N2, Tychus T1/T2): John rebuilds `dev`; `-Logic`/`-All` for Gate-approved; lane gates
  set thresholds (listed in the Review Build); hero asset lock; lane ordering note; Climber wording.
- Deleted `tools/peer_claude.ps1` + `.agents/skills/peer-claude/` (rule 8); no live references left.
- `[RULE-5 REVIEW]` `tools/check_repo.py` + `tools/test_check_repo.py`: doc-link prefix allowlist for `docs/devlog/`.

Checked (command → result):
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 861 game-path refs, 34 catalog refs, 102 python files, 43 listed tests, 114 doc links, 0 problems`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 11/11 planted violations caught by exactly their rule`
  (with the prefix check disabled the self-test fails: `clean fake repo should pass, got exit 1`).

Not checked:
- `tools/run_checks.ps1` — docs-only change, no build/test inputs touched.

Noticed, not touched:
- `docs/CODEBASE_MAP.md:27` points at a Gemini MCP config; covered by Code lane C1.

Needs from Hayden:
- sign-off on the `[RULE-5 REVIEW]` doc-link prefix allowlist commit

Next step:
- Hayden signs off the `[RULE-5 REVIEW]` check_repo commit in the next Review Build; John owns `docs/ROADMAP.md`.
