## 2026-12-14 — Claude (Builder) — C3 phase 0: asset dump + diff   (branch: tools/asset-dump, commits: 4ce6224..HEAD)

Status: Checked

Changed:
- `tools/run_ue_python.ps1`: generic headless runner (script, marker, JSON args). No existing runner takes a script arg
  (`run_retarget_rig.ps1` = manifest + Fab Vault staging; gym runners hardcode theirs). Refuses if an editor has this checkout open.
- `tools/ue5_dump_assets.py`: read-only, sorted, rounded JSON dump; fails on 0 assets, load failure or read error.
- `tools/diff_asset_dump.py` + `tools/test_diff_asset_dump.py`; `repo-checks.yml` runs the test and adds the tools to the tripwire.
- `docs/CODEBASE_MAP.md`: entries for the four tools.

Checked (command → result):
- Determinism: 2× `run_ue_python.ps1 -Script tools/ue5_dump_assets.py -Marker ASSET_DUMP_OK -ScriptArgs --out … --folders /Game/Art/Characters/Monsters/Goblin_Floor1 /Game/Data/AI`
  → `wrote 46 assets`; both SHA-256 `E4EF24BB…62474A`; `diff_asset_dump.py a b` → `ASSET_DIFF_SAME 46 assets identical`
- Catch: scratch script saved `MI_Ashen_Goblin_Floor1` CreviceDarken 0.35 in this worktree → `scalar_params.CreviceDarken: 0.2 -> 0.35`,
  `ASSET_DIFF_FAIL 1 difference(s) in 1 asset(s)` (exit 1). Reverted via `git checkout --`; `sha256sum -c` → `OK`; re-dump → `ASSET_DIFF_SAME`.
- Read-only: `git status --porcelain` identical before/after; 0 entries under the dumped folders. Empty folder → runner exit 1, no output.
- `python tools/test_diff_asset_dump.py` → `OK - 50 assertions: identical dumps exit 0, 14 planted differences exit 1, bad input exits 2` (stubbed diff → `FAIL - 42 problem(s)`)
- CI run 49429023869 FAILED `Repo invariants` (`/Game/A` docstring placeholder); fixed `fc69f50`; run 49429243847 → all jobs ✓.

Not checked:
- `tools/run_checks.ps1` (no C++/Content change); troll folders (not on `main`); dumps ran before `fc69f50` (docstring-only edit).
- PhysicsAsset bodies and StaticMesh sockets: not readable from UE 5.9 Python. Static switches: effective value, not override flag.

Known problems / still broken:
- nothing known. Loading may dirty packages in memory (never saved; logged as a warning; none in these runs).

Noticed, not touched:
- ~79 binaries (MetaHuman, VFX, WAV, concept JPGs) show modified right after checkout: raw git blobs vs LFS-pointer working copies.

Needs from Hayden:
- nothing (tripwire flags the workflow edit; it adds a test step and tripwire paths, weakens nothing).

Next step:
- C3 phase 1: dump goblin + troll on `main`, run the shared import path in a scratch checkout, diff.
