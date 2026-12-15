## 2026-12-15 — Builder — One-time LFS renormalize   (branch: chore/lfs-renormalize, commits: 1)

Status: Checked

Changed:
- 798 paths (770 uasset, 11 glb, 11 jpg, 4 umap, 1 fbx, 1 png): raw git blob -> LFS pointer, bytes identical.

Checked (command -> result):
- sha256(old blob) vs pointer oid + size, all 798 paths -> 798 match, 0 mismatch (list: Saved/QA/lfs_renormalize.txt, gitignored)
- python tools/check_lfs_diff.py --staged -> OK, 798 valid pointers, 0 problems
- python tools/check_repo.py -> OK, 0 problems
- CI and fresh-checkout status: reported to Kael in the handoff, not recorded here.

Not checked:
- Runtime/editor load of the assets — pointers carry identical bytes; no PIE run.

Known problems / still broken:
- Count is 798, above the ~79 estimate; John gets the real count before merge.

Noticed, not touched:
- docs/ASSET_SOURCES.md, tools/blender/grip_placements.json, tools/blender/grip_reference_poses.json
  show as modified after `git add --renormalize` with line-ending-only changes (diff is empty under
  --ignore-space-at-eol). No .gitattributes text/eol rule covers them (git check-attr: none);
  cause is likely core.autocrlf=true (system gitconfig) vs CRLF committed blobs. Excluded, no EOL commit.

Needs from Hayden:
- nothing

Next step:
- Kael merges after telling John and Tychus.
