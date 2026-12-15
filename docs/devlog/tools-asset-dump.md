## 2026-12-14 — Claude (Builder) — C3 phase 0: asset dump + diff   (branch: tools/asset-dump, commits: 4ce6224..HEAD)

Status: Checked

Changed:
- `tools/run_ue_python.ps1`: new generic headless runner (script + marker + args as JSON env). No existing runner takes a
  script argument (`run_retarget_rig.ps1` is manifest + Fab Vault staging only; the gym runners hardcode theirs), so
  this is the first one, not a second; C3 import scripts can reuse it. Refuses to run while an editor has this checkout open.
- `tools/ue5_dump_assets.py`: read-only sorted, rounded JSON dump (meshes, skeletal sockets/bones, MIs, textures,
  Ashen data assets via reflection, DataTables). Fails on 0 assets, load failure or any read error.
- `tools/diff_asset_dump.py` + `tools/test_diff_asset_dump.py`: per-asset/per-field diff, optional float tolerance file.
- `.github/workflows/repo-checks.yml`: runs the self-test; adds the three tools to the judge-change tripwire list.
- `docs/CODEBASE_MAP.md`: entries for the four tools.

Checked (command → result):
- CI `repo-checks` run 49429023869 FAILED `Repo invariants`: `[game-path] tools/ue5_dump_assets.py:8: /Game/A has no
  matching asset or folder under Content/` (docstring placeholder). Fixed in `fc69f50`; run 49429243847 → check-repo ✓,
  judge-change-tripwire ✓ (warns on the dump/diff tools, as intended).
- Determinism: two runs of `.\tools\run_ue_python.ps1 -Script tools/ue5_dump_assets.py -Marker ASSET_DUMP_OK -ScriptArgs @("--out","Saved/QA/AssetDump/main_a.json","--folders","/Game/Art/Characters/Monsters/Goblin_Floor1","/Game/Data/AI")` (then `main_b`)
  → `[ASSET_DUMP] wrote 46 assets from 2 folder(s)`; `Get-FileHash` both `E4EF24BB…62474A`;
  `python tools/diff_asset_dump.py main_a.json main_b.json` → `ASSET_DIFF_SAME 46 assets identical`
- Catch: scratch script set `MI_Ashen_Goblin_Floor1` `CreviceDarken` 0.2→0.35 and saved in this worktree, re-dumped →
  `MI_Ashen_Goblin_Floor1  scalar_params.CreviceDarken: 0.2 -> 0.35` / `ASSET_DIFF_FAIL 1 difference(s) in 1 asset(s)` (exit 1).
  Reverted with `git checkout -- <MI>`; `sha256sum -c` → `OK`; re-dump vs `main_a` → `ASSET_DIFF_SAME 46 assets identical`.
- Read-only: `git status --porcelain` identical before/after all dump runs; 0 entries under the two dumped folders;
  `find Content -newer <script>` empty after the dump-only runs.
- Fail-closed: `--folders /Game/DoesNotExist` → `UnrealEditor-Cmd exited with code 1`, no output file.
- `python tools/test_diff_asset_dump.py` → `[DIFF_ASSET_DUMP_SELFTEST] OK - 50 assertions: identical dumps exit 0, 14 planted differences exit 1, bad input exits 2`
  (with the diff stubbed to report nothing: `FAIL - 42 problem(s)`; with tolerance forced on: `FAIL - 16 problem(s)`).
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 862 game-path refs, 34 catalog refs, 104 python files, 43 listed tests, 114 doc links, 0 problems` (after `fc69f50`: 869 refs, 107 files, 0 problems)

Not checked:
- `tools/run_checks.ps1` — no C++/Content/test-list change. Dumps ran before `fc69f50`, which only edits a docstring line.
- PhysicsAsset bodies/constraints and StaticMesh sockets — not readable from UE 5.9 Python; dumped as class only / omitted.
- Static switch *override* flags — dump records each switch's effective value, not whether it is overridden.
- Troll folders — troll not on `main` yet.

Known problems / still broken:
- Loading can dirty packages in memory; the dump never saves, and logs a warning listing any (none in these runs).

Noticed, not touched:
- This checkout shows ~79 modified binaries (MetaHuman, VFX, WAV, concept JPGs) right after checkout: legacy raw
  blobs in git whose working copies are LFS pointers. Pre-existing; unrelated to this branch.

Needs from Hayden:
- nothing (the CI tripwire will flag the workflow edit; it only adds a test step and tripwire paths, weakens nothing).

Next step:
- C3 phase 1: dump goblin + troll folders on `main`, run the shared import path in a scratch checkout, diff.
