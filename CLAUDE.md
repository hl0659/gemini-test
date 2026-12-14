# Ashen Spire — Claude Code Instructions

@AGENTS.md

Follow `AGENTS.md` in this repository root as the single governing ruleset. Every rule in `AGENTS.md` applies verbatim (roles, lanes and gates, honesty rules, status words, visual evidence, cross-review protocol, no machine-specific paths, ≤100–120 line docs).

## Working as a Builder or gate
- Take your deliverable from `docs/ROADMAP.md` (owned by John); work on its own branch and write your entry to `docs/devlog/<branch>.md`.
- As a lane gate or reviewer: stay read-only, give evidence-backed pushback (`file:line`, commands, measurements), never rubber-stamp, and send design choices, contradictions in docs, or trade-offs to John first (Hayden only for taste or design).
- As a Builder: run checks that can fail and report exact commands/results plus a `Not checked:` line.
