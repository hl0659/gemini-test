# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-06 — Claude — Doc consolidation per Hayden's answers   (branch: docs/consolidate, commits: f7fd8f5..baf9d8c)

Status: Checked (repo checks) · docs content Unverified until Gemini cold review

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
- Push `docs/consolidate`; CI will need the `test-change-approved` label for the checker change.

Next step:
- Gemini cold-reviews `docs/consolidate`, starting with `docs/DECISIONS.md` vs. the deleted SCOPE_DECISIONS and `tools/check_repo.py` doc-link.

---

## 2026-12-06 — Gemini — Two-engineer peer setup + governing docs cleanup   (branch: docs/governing-docs-and-peer-setup, commits: f7b70b0..HEAD)

Status: Checked (check_repo + selftest; Claude cold-reviewed and cleared)

Changed:
- `CLAUDE.md`, `tools/peer_claude.ps1`, `.agents/skills/peer-claude/SKILL.md`: added collaborative two-engineer workflow (`consult`/`review`/`build` modes, UTF-8 piping, scoped `build` allowlist, error-preserving exit, `--resume`).
- `AGENTS.md` (v2.3): clarified Rule 4 vs. Rule 5 (agents may prototype/author freely; shipping new player-visible assets to `main` or paid spend requires Hayden's approval) and updated Roles for the peer workflow.
- `docs/SCOPE_DECISIONS.md` & `docs/ROADMAP.md` (brought over from `claude/scope-cut-milestone-a@982f7eb`, with `FAshen1PGuardPose` explicitly marked pending merge on that branch): updated Work Lanes, confirmed Rival Climber no-fairness-cap, fixed status word and A1/A1.5 consistency.
- `README.md`, `docs/DESIGN_BIBLE.md`, `docs/WORLD_BIBLE.md`, `docs/GAME_SYSTEMS_DESIGN.md`, `docs/ASSET_SPEC.md`, `docs/COLOR_VALUE_BIBLE.md`: reconciled per Hayden's audit (removed "no dummy-grinding" and "Dark-fantasy" lock; demoted `DESIGN_BIBLE.md` below line 5 to working direction; aligned class/specialization acquisition to 3 routes everywhere; aligned magic to six open-handed essences; softened zero-fill-lights to a guideline; kept deleveled world; softened fast-travel & RNG dodge rolls to maybe/TBD).
- `docs/DEVLOG.md` & `docs/DEVLOG_ARCHIVE.md`: kept 3 newest entries per `AGENTS.md`.

Checked (command → result):
- `.\tools\peer_claude.ps1 -Mode consult -Prompt "Smoke test..." -Json` → exit 0 (`claude-opus-5-5` loaded `CLAUDE.md` in `plan` mode)
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 6/6 planted violations caught by exactly their rule`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`

Not checked:
- `tools/peer_claude.ps1 -Mode build` (edit/worktree mode not exercised yet); UE/C++ build (docs/tooling only).

Known problems / still broken:
- `ASSET_SPEC.md` and `CODEBASE_MAP.md` still contain mixed UE 5.8/5.9 labels and a few doc-level machine paths (left out of this pass).

Needs from Hayden:
- Nothing — all 7 doc calls approved before merge.

Next step:
- Merge to `main` after Claude cold review, then resume A0 on `claude/scope-cut-milestone-a`.

---

## 2026-12-06 — Claude — Review of A0 + integration merge (branch: claude/elegant-brahmagupta-jjtxq6, commits: 6193440..HEAD)

Status: Unverified (review + merge only; nothing compiled)

Changed:
- Merged `gemini/a0-character-readability` into the Claude branch so A0 + A1 build together (code: no conflicts).
- `docs/proposals/CLAUDE_REVIEW_A0.md`: 4 Should-fix + 1 Nit on A0; 1P framing recommendation = C (data-driven,
  local-viewer-only 1P view layer now; high-guard clips later).

Not checked: compile of the merged branch; any A0 claim beyond reading the diff.

Needs from Hayden: nothing yet — later, pick guard height on screen from 2–3 stills.

Next step: Gemini builds the merged branch and runs the 22 tests (review doc §0).
