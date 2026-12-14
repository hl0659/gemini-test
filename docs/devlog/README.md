# Per-branch devlog entries

- Each branch writes its own entry to `docs/devlog/<branch>.md` (`/` → `-`, e.g. `a4/troll` → `a4-troll.md`), in the
  entry format from `AGENTS.md`. One file per branch, so parallel branches never conflict on a shared devlog.
- When Hayden approves a branch into `main`, John folds its entry into `docs/DEVLOG.md` (3 newest kept) and deletes
  the branch file. Only John edits `docs/ROADMAP.md`.
