#!/usr/bin/env python3
"""Log every new visible top-level window while agent work runs (Windows only, pure ctypes, no dependencies).

Why: our tools must never pop a window in front of Hayden (console flashes steal focus and kick him out of
fullscreen). A console flash lasts ~100 ms, so polling misses it; this uses an out-of-context SetWinEventHook on
EVENT_OBJECT_CREATE / EVENT_OBJECT_SHOW with a message loop, plus a 25 ms Toolhelp process tracker that caches each
process's parent, image and command line the moment it appears (short-lived parents are gone by the time a window
shows).

Usage (run from any shell; the watcher itself always runs hidden under pythonw with CREATE_NO_WINDOW):
  python tools/window_watch.py --start --out Saved/QA/WindowWatch/run.jsonl [--scope-pid <pid>]...
  ... do the work ...
  python tools/window_watch.py --stop --out Saved/QA/WindowWatch/run.jsonl   # stops it, prints the summary
  python tools/window_watch.py --summary --out Saved/QA/WindowWatch/run.jsonl
  python tools/window_watch.py --run --out x.jsonl --duration 30              # foreground, for debugging
  python tools/window_watch.py --self-test --out Saved/QA/WindowWatch/selftest.jsonl
      proves the watcher can fail: a child shows one tiny no-activate tool window offscreen (no focus steal, no
      taskbar entry); exit 0 only if exactly that window is counted (new_visible=1).
  python tools/window_watch.py --self-test --console --out Saved/QA/WindowWatch/selftest_console.jsonl
      opens real console windows (cmd, powershell, python with default flags); exit 0 only if each is counted.

Windows visible at start are recorded as the baseline and never counted. With --scope-pid, a window counts toward
new_visible only if its process descends from a scope pid (e.g. the agent harness), so Hayden's own new windows and
other agents' work are listed as other_visible instead. Console windows hosted by Windows Terminal (default terminal
delegation) have no useful parent; they are attributed to the console host process that the in-scope client started
within 2 s before (kind "delegated"). Summary line: WINDOW_WATCH new_visible=<n> other_visible=<m>.
Privacy: command lines are logged only for in-scope processes (out-of-scope apps can carry auth tokens); out-of-scope
windows keep image names only, and out-of-scope process starts are not logged.
Exit code of --stop / --summary: 0 if new_visible == 0, 1 otherwise, 2 if the log is missing or the watcher failed.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import subprocess
import sys
import threading
import time
from ctypes import wintypes
from pathlib import Path

if os.name != "nt":
    sys.exit("window_watch.py is Windows-only")

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ashen_paths import hidden_popen_kwargs  # noqa: E402

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
ntdll = ctypes.WinDLL("ntdll")

EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW = 0x8000, 0x8002
WINEVENT_OUTOFCONTEXT, WINEVENT_SKIPOWNPROCESS = 0x0000, 0x0002
OBJID_WINDOW, CHILDID_SELF, GA_ROOT = 0, 0, 2
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
TH32CS_SNAPPROCESS = 0x2
WM_TIMER, WM_QUIT = 0x0113, 0x0012
GWL_STYLE, GWL_EXSTYLE = -16, -20
CONSOLE_HOSTS = {"windowsterminal.exe", "openconsole.exe", "conhost.exe"}
CONSOLE_CLASSES = {"ConsoleWindowClass", "CASCADIA_HOSTING_WINDOW_CLASS"}

WinEventProc = ctypes.WINFUNCTYPE(None, wintypes.HANDLE, wintypes.DWORD, wintypes.HWND, wintypes.LONG,
                                  wintypes.LONG, wintypes.DWORD, wintypes.DWORD)
WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.SetWinEventHook.restype = wintypes.HANDLE
user32.SetWinEventHook.argtypes = [wintypes.DWORD, wintypes.DWORD, wintypes.HMODULE, WinEventProc,
                                   wintypes.DWORD, wintypes.DWORD, wintypes.DWORD]
user32.GetAncestor.restype = wintypes.HWND
user32.GetAncestor.argtypes = [wintypes.HWND, wintypes.UINT]
user32.GetWindowLongW.restype = ctypes.c_long
user32.GetWindowLongW.argtypes = [wintypes.HWND, ctypes.c_int]
user32.SetTimer.restype = ctypes.c_size_t
user32.SetTimer.argtypes = [wintypes.HWND, ctypes.c_size_t, wintypes.UINT, ctypes.c_void_p]
kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD), ("th32ProcessID", wintypes.DWORD),
                ("th32DefaultHeapID", ctypes.c_size_t), ("th32ModuleID", wintypes.DWORD),
                ("cntThreads", wintypes.DWORD), ("th32ParentProcessID", wintypes.DWORD),
                ("pcPriClassBase", ctypes.c_long), ("dwFlags", wintypes.DWORD), ("szExeFile", wintypes.WCHAR * 260)]


class UNICODE_STRING(ctypes.Structure):
    _fields_ = [("Length", wintypes.USHORT), ("MaximumLength", wintypes.USHORT), ("Buffer", ctypes.c_void_p)]


def snapshot() -> dict[int, tuple[int, str]]:
    """pid -> (ppid, exe name) for every running process."""
    out: dict[int, tuple[int, str]] = {}
    h = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if not h or h == wintypes.HANDLE(-1).value:
        return out
    try:
        e = PROCESSENTRY32W()
        e.dwSize = ctypes.sizeof(e)
        ok = kernel32.Process32FirstW(h, ctypes.byref(e))
        while ok:
            out[e.th32ProcessID] = (e.th32ParentProcessID, e.szExeFile)
            ok = kernel32.Process32NextW(h, ctypes.byref(e))
    finally:
        kernel32.CloseHandle(h)
    return out


def query_process(pid: int) -> dict:
    """Image path, command line and creation time (FILETIME int) of a live process; empty values if inaccessible."""
    info = {"image_path": "", "cmdline": "", "ctime": 0}
    h = kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not h:
        return info
    try:
        buf = ctypes.create_unicode_buffer(1024)
        size = wintypes.DWORD(1024)
        if kernel32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(size)):
            info["image_path"] = buf.value
        need = wintypes.ULONG(0)
        raw = ctypes.create_string_buffer(65536)
        # ProcessCommandLineInformation (60), Windows 8.1+, works with PROCESS_QUERY_LIMITED_INFORMATION.
        if ntdll.NtQueryInformationProcess(h, 60, raw, len(raw), ctypes.byref(need)) == 0:
            us = UNICODE_STRING.from_buffer(raw)
            if us.Buffer and us.Length:
                info["cmdline"] = ctypes.wstring_at(us.Buffer, us.Length // 2)
        t = [wintypes.FILETIME() for _ in range(4)]
        if kernel32.GetProcessTimes(h, *[ctypes.byref(x) for x in t]):
            info["ctime"] = (t[0].dwHighDateTime << 32) | t[0].dwLowDateTime
    finally:
        kernel32.CloseHandle(h)
    return info


class ProcTracker:
    """Caches pid -> {ppid, name, image_path, cmdline, ctime, seen} as soon as a process appears."""

    def __init__(self, scope: set[int], log) -> None:
        self.scope = set(scope)
        self.log = log
        self.cache: dict[int, dict] = {}
        self.lock = threading.RLock()
        self.stop = threading.Event()
        self.refresh(initial=True)
        # A scope pid counts only while it is the same process (pids are reused): pin each to its creation time.
        self.scope_ctime = {pid: self.cache[pid]["ctime"] for pid in self.scope if pid in self.cache}
        missing = sorted(self.scope - set(self.scope_ctime))
        if missing:
            raise SystemExit(f"window_watch: scope pid(s) not running: {missing}")

    def _add(self, pid: int, ppid: int, name: str, initial: bool) -> dict:
        rec = {"pid": pid, "ppid": ppid, "name": name, "seen": time.time(), **query_process(pid)}
        self.cache[pid] = rec
        if not initial and self.in_scope(pid):  # out-of-scope processes are Hayden's: not logged at all
            self.log({"kind": "proc", "t": rec["seen"], "in_scope": True, **rec})
        return rec

    def refresh(self, initial: bool = False) -> None:
        snap = snapshot()
        now = time.time()
        with self.lock:
            for pid, (ppid, name) in snap.items():
                old = self.cache.get(pid)
                if old is None or "gone" in old or old["ppid"] != ppid or old["name"] != name:  # new or pid reused
                    self._add(pid, ppid, name, initial)
            for pid, rec in self.cache.items():
                if pid not in snap and "gone" not in rec:
                    rec["gone"] = now  # kept for chains of its children; never adopts a later process

    def get(self, pid: int) -> dict | None:
        with self.lock:
            rec = self.cache.get(pid)
        if rec is None:
            self.refresh()
            with self.lock:
                rec = self.cache.get(pid)
        return rec

    def chain(self, pid: int, depth: int = 8) -> list[dict]:
        out, seen = [], set()
        rec = self.get(pid)
        while rec and len(out) < depth and rec["pid"] not in seen:
            seen.add(rec["pid"])
            out.append(rec)
            parent = self.cache.get(rec["ppid"])
            if (not parent or (parent["ctime"] and rec["ctime"] and parent["ctime"] > rec["ctime"])
                    or parent.get("gone", rec["seen"] + 1) < rec["seen"] - 0.1):
                break  # parent unknown, pid reused by a younger process, or a dead record older than this child
            rec = parent
        return out

    def in_scope(self, pid: int) -> bool:
        if not self.scope:
            return True
        return any(r["pid"] in self.scope_ctime and r["ctime"] == self.scope_ctime[r["pid"]]
                   for r in self.chain(pid, depth=32))

    def public(self, chain: list[dict], in_scope: bool) -> list[dict]:
        """Chain entries for the log. Command lines of out-of-scope processes (Hayden's own apps, which can carry
        tokens) are never written; their image names are enough to see that a window was not ours."""
        return [{"pid": r["pid"], "name": r["name"], "image_path": r["image_path"],
                 "cmdline": r["cmdline"] if in_scope else ""} for r in chain]

    def run(self) -> None:
        while not self.stop.wait(0.025):
            self.refresh()


def window_text(hwnd, fn) -> str:
    buf = ctypes.create_unicode_buffer(512)
    fn(hwnd, buf, 512)
    return buf.value


def visible_toplevel_windows() -> set[int]:
    found: set[int] = set()

    def cb(hwnd, _):
        if user32.IsWindowVisible(hwnd):
            found.add(int(hwnd))
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found


def watch(out: Path, scope: set[int], duration: float) -> int:
    out.parent.mkdir(parents=True, exist_ok=True)
    stop_file = Path(str(out) + ".stop")
    ready_file = Path(str(out) + ".ready")
    for p in (out, stop_file, ready_file, Path(str(out) + ".summary.txt")):
        p.unlink(missing_ok=True)
    fh = open(out, "w", encoding="utf-8")
    wlock = threading.Lock()

    def log(rec: dict) -> None:
        with wlock:
            fh.write(json.dumps(rec, ensure_ascii=False) + "\n")
            fh.flush()

    tracker = ProcTracker(scope, log)
    baseline = visible_toplevel_windows()
    log({"kind": "start", "t": time.time(), "pid": os.getpid(), "scope": sorted(scope), "baseline": len(baseline)})
    reported: set[int] = set()

    def on_event(_hook, event, hwnd, id_obj, id_child, _thread, _ms):
        if id_obj != OBJID_WINDOW or id_child != CHILDID_SELF or not hwnd:
            return
        try:
            h = int(hwnd)
            if user32.GetAncestor(hwnd, GA_ROOT) != hwnd:
                return
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            tracker.get(pid.value)  # cache the process chain now, even for hidden creates
            if event != EVENT_OBJECT_SHOW or h in baseline or h in reported or not user32.IsWindowVisible(hwnd):
                return
            reported.add(h)
            rect = wintypes.RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(rect))
            cls = window_text(hwnd, user32.GetClassNameW)
            chain = tracker.chain(pid.value)
            rec = {"kind": "window", "t": time.time(), "hwnd": h, "class": cls,
                   "title": window_text(hwnd, user32.GetWindowTextW), "pid": pid.value,
                   "rect": [rect.left, rect.top, rect.right, rect.bottom],
                   "style": user32.GetWindowLongW(hwnd, GWL_STYLE) & 0xFFFFFFFF,
                   "exstyle": user32.GetWindowLongW(hwnd, GWL_EXSTYLE) & 0xFFFFFFFF,
                   "in_scope": tracker.in_scope(pid.value)}
            pub = tracker.public(chain, rec["in_scope"])
            rec["chain"] = pub
            if pub:
                rec.update(image=pub[0]["name"], cmdline=pub[0]["cmdline"])
            if len(pub) > 1:
                rec.update(parent_pid=pub[1]["pid"], parent_image=pub[1]["name"], parent_cmdline=pub[1]["cmdline"])
            if not rec["in_scope"] and (cls in CONSOLE_CLASSES or rec.get("image", "").lower() in CONSOLE_HOSTS):
                # Default-terminal delegation: the window belongs to a host the client did not parent. Attribute it
                # to an in-scope console host started in the last 2 s, if any.
                now = time.time()
                with tracker.lock:
                    cands = [r for r in tracker.cache.values() if r["name"].lower() in CONSOLE_HOSTS
                             and now - r["seen"] < 2.0]
                cands = [r for r in cands if tracker.in_scope(r["pid"])]
                if cands:
                    host = max(cands, key=lambda r: r["seen"])
                    rec.update(kind="window", delegated_from=[{k: r[k] for k in ("pid", "name", "cmdline")}
                                                              for r in tracker.chain(host["pid"])], in_scope=True)
            log(rec)
        except Exception as exc:  # never let a callback exception kill the hook silently
            log({"kind": "error", "t": time.time(), "error": repr(exc)})

    proc = WinEventProc(on_event)
    hooks = [user32.SetWinEventHook(ev, ev, None, proc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS)
             for ev in (EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW)]
    if not all(hooks):
        log({"kind": "error", "t": time.time(), "error": "SetWinEventHook failed"})
        fh.close()
        return 2
    t = threading.Thread(target=tracker.run, daemon=True)
    t.start()
    ready_file.write_text(str(os.getpid()), encoding="utf-8")
    user32.SetTimer(None, 0, 200, None)
    deadline = time.time() + duration if duration > 0 else None
    msg = wintypes.MSG()
    while user32.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
        if msg.message == WM_TIMER and (stop_file.exists() or (deadline and time.time() > deadline)):
            break
        user32.TranslateMessage(ctypes.byref(msg))
        user32.DispatchMessageW(ctypes.byref(msg))
    for h in hooks:
        user32.UnhookWinEvent(h)
    tracker.stop.set()
    t.join(1)
    log({"kind": "stop", "t": time.time()})
    fh.close()
    Path(str(out) + ".summary.txt").write_text(summarize(out), encoding="utf-8")
    ready_file.unlink(missing_ok=True)
    return 0


def summarize(out: Path) -> str:
    recs = [json.loads(line) for line in out.read_text(encoding="utf-8").splitlines() if line.strip()]
    start = next((r for r in recs if r["kind"] == "start"), None)
    stopped = any(r["kind"] == "stop" for r in recs)
    wins = [r for r in recs if r["kind"] == "window"]
    errors = [r for r in recs if r["kind"] == "error"]
    groups: dict[tuple, list[dict]] = {}
    for w in wins:
        key = (w["in_scope"], w.get("image", "?"), w.get("parent_image", "?"), w["class"])
        groups.setdefault(key, []).append(w)
    lines = [f"window_watch log: {out}",
             f"baseline windows excluded: {start['baseline'] if start else '?'}; scope pids: "
             f"{start['scope'] if start else '?'}; processes started: {sum(r['kind'] == 'proc' for r in recs)}; "
             f"errors: {len(errors)}; cleanly stopped: {stopped}"]
    for (in_scope, img, parent, cls), ws in sorted(groups.items(), key=lambda kv: (not kv[0][0], -len(kv[1]))):
        w = ws[0]
        lines.append(f"[{'OURS' if in_scope else 'other'}] {len(ws)}x  {img} (class {cls}) <- {parent}")
        lines.append(f"    title: {w['title'][:120]!r}")
        for c in w["chain"][:6]:
            lines.append(f"    pid {c['pid']} {c['name']}: {c['cmdline'][:200]}")
        for c in w.get("delegated_from", [])[:6]:
            lines.append(f"    delegated from pid {c['pid']} {c['name']}: {c['cmdline'][:200]}")
    for e in errors[:5]:
        lines.append(f"[error] {e['error']}")
    ours = sum(1 for w in wins if w["in_scope"])
    lines.append(f"WINDOW_WATCH new_visible={ours} other_visible={len(wins) - ours}")
    return "\n".join(lines) + "\n"


PROBE_CLASS = "AshenWindowWatchProbe"
PROBE_SRC = r"""
import ctypes, time
from ctypes import wintypes
u = ctypes.WinDLL("user32"); k = ctypes.WinDLL("kernel32")
WNDPROC = ctypes.WINFUNCTYPE(ctypes.c_ssize_t, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
u.DefWindowProcW.restype = ctypes.c_ssize_t
u.DefWindowProcW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
u.CreateWindowExW.restype = wintypes.HWND
u.CreateWindowExW.argtypes = [wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD, ctypes.c_int,
                              ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.HWND, wintypes.HMENU,
                              wintypes.HINSTANCE, wintypes.LPVOID]
class WNDCLASSW(ctypes.Structure):
    _fields_ = [("style", wintypes.UINT), ("lpfnWndProc", WNDPROC), ("cbClsExtra", ctypes.c_int),
                ("cbWndExtra", ctypes.c_int), ("hInstance", wintypes.HINSTANCE), ("hIcon", wintypes.HICON),
                ("hCursor", wintypes.HANDLE), ("hbrBackground", wintypes.HBRUSH), ("lpszMenuName", wintypes.LPCWSTR),
                ("lpszClassName", wintypes.LPCWSTR)]
proc = WNDPROC(lambda h, m, w, l: u.DefWindowProcW(h, m, w, l))
wc = WNDCLASSW(lpfnWndProc=proc, lpszClassName="%s")
u.RegisterClassW(ctypes.byref(wc))
WS_POPUP, WS_EX_TOOLWINDOW, WS_EX_NOACTIVATE, SW_SHOWNOACTIVATE = 0x80000000, 0x80, 0x08000000, 4
h = u.CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "%s", "window_watch probe", WS_POPUP,
                      -32000, -32000, 8, 8, None, None, None, None)
u.ShowWindow(h, SW_SHOWNOACTIVATE)
time.sleep(0.5)
u.DestroyWindow(h)
""" % (PROBE_CLASS, PROBE_CLASS)


# --self-test --console: a hidden child opens one REAL console window per launch below with CREATE_NEW_CONSOLE (what
# an unhidden launch from a console-less parent does) and prints when each ran; every one must be counted.
CONSOLE_PROBE_SRC = r"""
import json, subprocess, sys, time
probes = {"cmd": ["cmd", "/c", "ping", "-n", "3", "127.0.0.1"],
          "powershell": ["powershell", "-NoProfile", "-c", "Start-Sleep 2"],
          "python": [sys.executable, "-c", "import time; time.sleep(2)"]}
out = []
for name, cmd in probes.items():
    t0 = time.time()
    subprocess.run(cmd, timeout=60, creationflags=0x10)  # CREATE_NEW_CONSOLE: visible on purpose
    out.append([name, t0, time.time() + 1.0])
    time.sleep(1.5)
print(json.dumps(out))
"""


def self_test(out: Path, console: bool) -> int:
    """Watch this process's descendants while a child shows one probe window; exactly 1 must be counted.
    --console instead opens one REAL console window per probe (on Windows 11 usually hosted by Windows Terminal,
    outside our process tree, so this proves the delegated-window attribution): each
    must be counted as ours (CONSOLE_PROBE_SRC). It flashes real windows, so it is opt-in."""
    me = str(Path(__file__).resolve())
    base = [sys.executable, me, "--out", str(out)]
    if subprocess.run(base + ["--start", "--scope-pid", str(os.getpid())], **hidden_popen_kwargs()).returncode != 0:
        print("WINDOW_WATCH_SELFTEST FAIL - watcher did not start")
        return 1
    starts: list[tuple[str, float, float]] = []
    try:
        if console:
            p = subprocess.run([sys.executable, "-c", CONSOLE_PROBE_SRC], check=True, timeout=120,
                               capture_output=True, text=True, **hidden_popen_kwargs())
            starts = [tuple(x) for x in json.loads(p.stdout)]
        else:
            subprocess.run([sys.executable, "-c", PROBE_SRC], check=True, timeout=30, **hidden_popen_kwargs())
        time.sleep(0.5)
    finally:
        r = subprocess.run(base + ["--stop"], capture_output=True, text=True, **hidden_popen_kwargs())
    wins = [json.loads(line) for line in out.read_text(encoding="utf-8").splitlines() if '"kind": "window"' in line]
    if console:
        miss = [n for n, t0, t1 in starts if not any(w["in_scope"] and t0 <= w["t"] <= t1 for w in wins)]
        if not miss and "WINDOW_WATCH new_visible=0 " not in r.stdout:
            print(f"WINDOW_WATCH_SELFTEST OK - every console probe was counted ({', '.join(n for n, _, _ in starts)}); "
                  f"classes: {sorted({w['class'] for w in wins if w['in_scope']})}")
            return 0
        print(f"WINDOW_WATCH_SELFTEST FAIL - console probes not counted: {miss}; summary:\n{r.stdout}{r.stderr}")
        return 1
    probes = [w for w in wins if w["class"] == PROBE_CLASS and w["in_scope"]]
    if len(probes) == 1 and "WINDOW_WATCH new_visible=1 " in r.stdout:
        print("WINDOW_WATCH_SELFTEST OK - the probe window was caught (new_visible=1, process chain "
              f"{' <- '.join(c['name'] for c in probes[0]['chain'][:3])})")
        return 0
    print(f"WINDOW_WATCH_SELFTEST FAIL - probe windows caught: {len(probes)}; summary:\n{r.stdout}{r.stderr}")
    return 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--start", action="store_true", help="launch a hidden watcher (pythonw) and return once ready")
    mode.add_argument("--stop", action="store_true", help="stop the watcher writing --out and print the summary")
    mode.add_argument("--summary", action="store_true", help="print the summary of an existing --out log")
    mode.add_argument("--run", action="store_true", help="watch in this process (what --start launches)")
    mode.add_argument("--self-test", action="store_true", help="prove the watcher catches a (harmless) probe window")
    ap.add_argument("--out", required=True, type=Path, help="JSON-lines log path")
    ap.add_argument("--scope-pid", type=int, action="append", default=[], help="count only descendants of this pid")
    ap.add_argument("--console", action="store_true", help="--self-test: open real console windows (see self_test)")
    ap.add_argument("--duration", type=float, default=0, help="--run: stop after N seconds (0 = until --stop)")
    a = ap.parse_args()
    out = a.out.resolve()
    if a.run:
        return watch(out, set(a.scope_pid), a.duration)
    if a.self_test:
        return self_test(out, a.console)
    if a.start:
        pyw = Path(sys.executable).with_name("pythonw.exe")
        exe = str(pyw) if pyw.exists() else sys.executable
        cmd = [exe, str(Path(__file__).resolve()), "--run", "--out", str(out)]
        for pid in a.scope_pid:
            cmd += ["--scope-pid", str(pid)]
        Path(str(out) + ".ready").unlink(missing_ok=True)
        out.parent.mkdir(parents=True, exist_ok=True)
        subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         close_fds=True, **hidden_popen_kwargs(detached=True))
        for _ in range(200):
            if Path(str(out) + ".ready").exists():
                print(f"WINDOW_WATCH started pid={Path(str(out) + '.ready').read_text().strip()} out={out}")
                return 0
            time.sleep(0.05)
        print("WINDOW_WATCH failed to start (no .ready marker after 10 s)", file=sys.stderr)
        return 2
    if a.stop:
        ready = Path(str(out) + ".ready")
        if not ready.exists():
            print(f"WINDOW_WATCH no running watcher for {out}", file=sys.stderr)
            return 2
        Path(str(out) + ".stop").write_text("stop", encoding="utf-8")
        for _ in range(200):
            if not ready.exists():
                break
            time.sleep(0.05)
        else:
            print("WINDOW_WATCH watcher did not stop within 10 s", file=sys.stderr)
            return 2
    if not out.exists():
        print(f"WINDOW_WATCH no log at {out}", file=sys.stderr)
        return 2
    text = summarize(out)
    sys.stdout.write(text)
    return 0 if "new_visible=0 " in text else 1


if __name__ == "__main__":
    sys.exit(main())
