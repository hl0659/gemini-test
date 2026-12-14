## 2026-12-14 — Claude (Builder) — Studio workflow docs   (branch: docs/studio-workflow, commits: 75ca9c4..HEAD)

Status: Checked (docs only; awaiting Kael + Tychus review, not merged)

Changed:
- `AGENTS.md`: v3.0 — named roles (Hayden/John/Kael/Tychus/Mira/Builders), Code + Art lanes, Gate-approved status,
  `dev` integration branch, collisions + fast lane rules, Tychus-first visual barrier, daily Review Build, Mira as
  critic, per-branch devlog, only John edits ROADMAP.
- `CLAUDE.md`, `README.md`: removed the retired `tools/peer_claude.ps1` pairing instructions; indexed `docs/devlog/`.
- `docs/ROADMAP.md`: rest of Milestone A as Code (C1–C6) and Art (V1–V4) lanes with owners; parallel + parked lists.
- `docs/DECISIONS.md`: Hayden 2026-12-14 — workflow approved, daily Review Builds, Ash Hound parked to Milestone C.
- `docs/devlog/README.md`: how per-branch entries work.

Checked (command → result):
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 861 game-path refs, 34 catalog refs, 102 python files, 43 listed tests, 117 doc links, 0 problems`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 10/10 planted violations caught by exactly their rule`

Not checked:
- `tools/run_checks.ps1` — docs-only change, no build/test inputs touched.
- Wording review by Kael/Tychus — next step.

Noticed, not touched:
- `tools/peer_claude.ps1` and `.agents/skills/peer-claude/` still exist (retired workflow) — Kael to decide on deletion.
- `check_repo.py` doc-link allowlist covers only `docs/DEVLOG.md`; `docs/devlog/*.md` entries naming later-deleted docs
  would fail. Not broken today; a `[RULE-5 REVIEW]` change if it bites.
- `docs/CODEBASE_MAP.md:27` points at a Gemini MCP config; covered by Code lane C1.

Needs from Hayden:
- nothing

Next step:
- Kael and Tychus review this branch; John then owns `docs/ROADMAP.md`.
