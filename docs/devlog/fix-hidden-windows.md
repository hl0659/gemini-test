## 2026-12-15 — Builder (Kael item 50) — Hidden windows: nothing we start opens a window   (branch: fix/hidden-windows)

Status: Unverified (proof run in progress; this entry is rewritten with results before hand-off)

Changed:
- tools/window_watch.py: WinEvent hook watcher, logs every new visible top-level window + process chain.
- tools/ashen_paths.py: hidden_popen_kwargs(); every tools/ subprocess spawn routed through it.
- tools/check_repo.py: rule hidden-launch ([RULE-5 REVIEW] a3b47ef).
- tools/AshenEnv.ps1: Invoke-AshenPolite -FilePath (CreateNoWindow), Start-AshenPackagedGame, Invoke-AshenBlender.

Not checked:
- everything — proof run pending.
