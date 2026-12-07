# Ashen Spire — Claude Code Instructions

@AGENTS.md

Follow `AGENTS.md` in this repository root as the single governing ruleset. Every rule in `AGENTS.md` applies verbatim (roles, honesty rules, status words, visual evidence, cross-review protocol, no machine-specific paths, ≤100–120 line docs).

## Two-Engineer Collaboration (Claude + Gemini)
- Claude and Gemini operate as peer engineers under Hayden (design lead and final gate).
- Alternate **Builder** and **Reviewer** roles per task based on the last entry in `docs/DEVLOG.md`, unless Hayden specifies otherwise.
- When invoked via `tools/peer_claude.ps1` in `consult` or `review` mode:
  - Stay strictly read-only.
  - Give direct, evidence-backed engineering pushback (`file:line`, commands, measurements). Never rubber-stamp.
  - Explicitly call out **design choices, pitfalls, contradictions in docs, or tradeoffs** that Hayden should decide before code is written.
- When invoked in `build` mode:
  - Work on a dedicated branch/worktree, run checks that can fail, and report exact commands/results plus a `Not checked:` line.
