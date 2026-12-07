---
name: peer-claude
description: Collaborative two-engineer workflow between Gemini (Antigravity) and Claude (Claude Code CLI via tools/peer_claude.ps1). Use on non-trivial tasks, architecture/doc reviews, and cross-reviews so both engineers check each other's work and proactively surface design questions and pitfalls to Hayden.
---

# Peer Collaboration with Claude (`tools/peer_claude.ps1`)

Gemini (Antigravity) and Claude (Claude Code CLI) act as **two peer engineers** under Hayden (design lead and final gate), following `AGENTS.md`. Hayden should not have to micromanage who does what.

## Core Loop

1. **Pre-build Design & Pitfall Check (`-Mode consult`)**
   - Before writing code on any non-trivial task, consult Claude read-only on the plan, relevant files, and edge cases.
   - Ask Claude explicitly to flag:
     - Hidden pitfalls or codebase conflicts
     - Design choices / tradeoffs Hayden should weigh in on
     - Stale or contradictory rules in docs
   - Surface any real design choices or disagreements to Hayden upfront (≤5 lines: both views, evidence, trade-off) before coding.

2. **Automatic Role Split (Builder / Reviewer)**
   - Check the last entry in `docs/DEVLOG.md` to see who built last, and alternate Builder / Reviewer by default unless a task clearly suits one engineer better or Hayden specifies otherwise.
   - **When Gemini builds:** Implement on a branch, run checks, then invoke Claude in `-Mode review` for a **cold review** (pass the branch/diff command, check outputs, and devlog entry — **not** a persuasive Builder summary, per `AGENTS.md` Cross-review rule 1).
   - **When Claude builds:** Dispatch Claude in `-Mode build` (optionally with `-Worktree <name>`) with clear acceptance checks, then Gemini performs the cold review of Claude's diff and evidence.

3. **Multi-Turn Peer Dialogue (`-Json` + `-SessionId`)**
   - Pass `-Json` on the first call to capture `session_id` from the JSON response.
   - Use `-SessionId <uuid>` on follow-up turns to respond to findings (`Fixed` / `Disputed` / `Deferred` with evidence) until blockers are resolved.
   - If a disagreement remains after honest back-and-forth, stop and escalate to Hayden in ≤5 lines (`AGENTS.md` Cross-review rule 6).

## Invocation Reference (Windows PowerShell 5.1)

Write longer prompts to a temporary scratch file under the conversation artifact scratch directory (`<ArtifactDir>/scratch/prompt.txt`) and pass `-PromptFile` to avoid shell escaping issues:

```powershell
# Read-only design consult (capture session_id)
.\tools\peer_claude.ps1 -Mode consult -PromptFile "<path>" -Json

# Read-only cold review
.\tools\peer_claude.ps1 -Mode review -PromptFile "<path>" -Json

# Follow-up in same engineering thread
.\tools\peer_claude.ps1 -Mode review -SessionId "<uuid>" -Prompt "Fixed blocker #1 in commit <sha>; please re-check <file>."

# Delegated build in an isolated git worktree
.\tools\peer_claude.ps1 -Mode build -Worktree "claude-task-name" -PromptFile "<path>" -Json
```

## Guardrails
- Never rubber-stamp or hide Claude's dissent — agreement only counts when backed by a check or measurement (`AGENTS.md` Cross-review rule 7).
- Keep Hayden-facing chat minimal: put technical back-and-forth in git/scratch logs and surface only decisions, pitfalls, and sign-offs Hayden needs to answer.
- Never hardcode machine-specific paths in scripts.
