## 2026-12-14 — Claude (Builder) — Line-ending rule   (branch: chore/eol-attributes)

Status: Checked

Changed:
- .gitattributes: add `* text=auto` above the LFS lines (LFS lines unchanged, still `-text`).
- docs/ASSET_SOURCES.md, tools/blender/grip_placements.json, tools/blender/grip_reference_poses.json:
  CRLF -> LF (the only 3 tracked blobs with CRLF; line-ending-only).

Checked (command → result):
- `git ls-files --eol | grep -E '^i/(crlf|mixed)'` (before) → the 3 files above
- `git diff --cached --ignore-space-at-eol --stat` → only `.gitattributes | 3 +++`
- `git check-attr -a -- x.uasset x.png` → `filter: lfs`, `text: unset`

Not checked:
- Fresh-clone status / CI: see report to Kael.
- Windows tools that may have assumed CRLF in those 3 files (none found by eye).

Known problems / still broken:
- nothing

Needs from Hayden:
- nothing

Next step:
- Kael gate.
