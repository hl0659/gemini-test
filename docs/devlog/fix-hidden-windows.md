## 2026-12-15 — Builder (Kael item 50) — Hidden windows: nothing we start opens a window   (branch: fix/hidden-windows, commits: 6a94a4e..HEAD)

Status: Checked

Changed:
- tools/window_watch.py: WinEvent hook watcher (new visible top-level windows + process chain); Windows Terminal-hosted consoles attributed via the in-scope conhost; scope pids pinned to creation time; dead pids never adopt children; `--self-test --console` opens real cmd/powershell/python consoles and must count each.
- tools/ashen_paths.py + 20 tools/*.py: every spawn passes hidden_popen_kwargs(); tools/check_repo.py rule hidden-launch ([RULE-5 REVIEW] a3b47ef).
- tools/AshenEnv.ps1: Invoke-AshenPolite -FilePath = CreateNoWindow (.bat/.cmd via hidden cmd /d /s /c); Start/Stop-AshenPackagedGame (Stop kills the tree: the bootstrap exe leaves the real binary running); Invoke-AshenBlender.
- tools/nightly_cook_check.ps1: scheduled task starts via conhost --headless (plain powershell.exe = a console for the whole run).

Checked (command → result):
- window_watch.py --self-test / --self-test --console → OK new_visible=1 / OK (cmd, powershell, python counted); with both attributions disabled → FAIL (exit 1)
- launcher measure, fresh console: powershell -WindowStyle Hidden → new_visible=2; conhost --headless powershell → new_visible=0
- watcher scoped to a pythonw parent around git fetch/commit+hooks, gh, 13 python/ps tools (3 from pythonw), Invoke-AshenBlender -b, run_ue_python, Build.bat via Invoke-AshenPolite, run_checks -All → WINDOW_WATCH new_visible=0 other_visible=0 (1807 processes)
- same, package_review_build (overlay, RunUAT via Invoke-AshenPolite) + 30 s offscreen packaged game → new_visible=0 (package PASS 89 s; game loaded L_MiniDungeon)
- watcher scoped to Orca.exe for ~80 min, 3147 processes (all bots, workers, Orca git polling) → only the 8 windows I opened on purpose
- codex sandbox -- cmd / powershell from a hidden console → new_visible=0
- check_repo → OK 0 problems; test_check_repo → 21/21; test_nightly_cook_check → 51 assertions; run_checks -Logic → 36/36
- run_checks -All (with overlay, under the watcher) → BUILD PASS, 36/36 logic, 7/7 render

Not checked:
- live Codex (Mira) session under the watcher: none ran in the window; agy (Tychus) ran its hooks without windows
- the reported "hundreds of cmd windows": not reproduced by any current source (see Known problems)
- conhost --headless hides exit codes (scheduler shows 0): read Saved/QA/Nightly instead

Known problems / still broken:
- Outside the repo: "Claude Remote Control" scheduled task (powershell -WindowStyle Hidden, once at logon) flashes 1 window.

Needs from Hayden:
- nothing (Kael reports the out-of-repo task)

Next step:
- build/review-hub: route RunUAT through Invoke-AshenPolite -FilePath (2-line diff in the hand-off).
