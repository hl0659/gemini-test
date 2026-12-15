#!/usr/bin/env python3
"""Ashen Spire repo invariant check (INFRA #1). Runs anywhere, no UE needed:  python tools/check_repo.py

Exits non-zero if any invariant is broken. Every rule must stay zero-false-positive: a check people learn to
ignore is worse than none. To accept an exception, add it to the matching ALLOW_* table below with a reason
(that diff is reviewed like a threshold change).

Rules:
  game-path      Full /Game/... paths in Source/ and tools/ resolve to a Content/ .uasset/.umap or folder.
  machine-path   No drive-letter absolute paths in Source/, tools/, Config/ code (use tools/ashen_paths.py or
                 tools/AshenEnv.ps1, which read UE5_ROOT / BLENDER_EXE).
  socket-writer  Socket writes only via tools/ue5_apply_socket_contract.py (C++ helper it calls is the only
                 native writer).
  catalog-ref    Files referenced by GearCatalog.json / socket_contract.json exist (/Game paths in Content/,
                 repo paths in git or listed in docs/ASSET_SOURCES.md).
  python-syntax  Every tracked .py parses without SyntaxError or SyntaxWarning.
  test-list      tools/expected_tests.txt matches the automation tests defined in Source/ for its filter.
  no-retrack     No tracked file under a FORBIDDEN_TRACKED_PREFIXES folder (e.g. ArtSource/Exports/: gitignored
                 DCC export dumps that were untracked once; `git add -f` must not bring them back).
  doc-link       Every docs/....md path quoted in a tracked doc or code file is a tracked file. Not flagged:
                 git-history refs (<rev>:docs/X.md), placeholders (docs/<name>.md, docs/*.md), other projects'
                 nested docs/ folders (Foo/docs/X.md), files in ALLOW_DOC_LINK_HISTORY, and files under
                 ALLOW_DOC_LINK_HISTORY_PREFIXES (docs/devlog/).
  codebase-map   docs/CODEBASE_MAP.md stays true: every `backticked` repo path in it (tools/..., Source/..., Config/...,
                 docs/..., Content/..., ArtSource/..., .agents/...; backslashes read as /) is a tracked file or folder (or is listed in
                 docs/ASSET_SOURCES.md), every `/Game/...` path resolves under Content/, and every
                 Source/<Module>/Public/*.h is named at least once (by file stem). Tokens holding placeholder
                 characters (< > * { } $ |) are not checked.
"""
from __future__ import annotations

import re
import subprocess
import sys
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONTENT = ROOT / "Content"

# /Game paths that intentionally don't exist yet (output folders a script creates). Keep tiny, give a reason.
ALLOW_MISSING_GAME_PATHS = {
    "/Game/Art/Animations/JohnAshenSpire/MotionMatching": "output package created by ue5_retarget_gas_and_combat_to_john.py",
}
# Only these files may write sockets.
SOCKET_WRITER_PY = "tools/ue5_apply_socket_contract.py"
SOCKET_WRITER_CPP = "Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp"
# Folders that are gitignored build/export output and must never be tracked again (prefix -> reason).
FORBIDDEN_TRACKED_PREFIXES = {
    "ArtSource/Exports/": "gitignored export dumps that were untracked once (git add -f brings them back); keep them out of git",
}
# The checker and its self-test quote violations on purpose; they are not scanned.
SELF_FILES = {"tools/check_repo.py", "tools/test_check_repo.py"}
# History records may name docs that were deleted since; doc-link does not scan them.
ALLOW_DOC_LINK_HISTORY = {
    "docs/DEVLOG.md": "session log: entries describe past repo states, incl. docs deleted since (AGENTS.md devlog format)",
}
ALLOW_DOC_LINK_HISTORY_PREFIXES = {
    "docs/devlog/": "per-branch devlog entries may name files their branch deleted",
}

CODE_EXT = {".cpp", ".h", ".py", ".ps1", ".json", ".cs", ".ini", ".bat", ".cmd"}
GAME_PATH_RE = re.compile(r"/Game/[A-Za-z0-9_/.\-]+")
# A drive letter that is not part of a word (so "https://" never matches), then a slash.
DRIVE_PATH_RE = re.compile(r"(?<![A-Za-z0-9_])[A-Za-z]:[\\/]+[A-Za-z_.$]")
PY_SOCKET_WRITE_RE = re.compile(r"upsert_skeletal_mesh_socket|\badd_socket\b|SkeletalMeshSocket\s*\(")
CPP_SOCKET_WRITE_RE = re.compile(r"NewObject<\s*USkeletalMeshSocket\s*>|\bUpsertSkeletalMeshSocket\s*\(")
TEST_DEF_RE = re.compile(r'IMPLEMENT_\w*AUTOMATION_TEST\w*\s*\(\s*\w+\s*,\s*"([^"]+)"')
DOC_EXT = CODE_EXT | {".md", ".txt", ".yml", ".yaml"}
# "docs/" not glued to a word, a path ("Foo/docs/") or a git revision ("abc123:docs/"); placeholder characters such as
# < > * { are outside the path class, so "docs/<name>.md" and "docs/*.md" never match.
DOC_LINK_RE = re.compile(r"(?<![\w/.:\-])docs/[\w./\-]+\.md\b")
CODEBASE_MAP = "docs/CODEBASE_MAP.md"
BACKTICK_RE = re.compile(r"`([^`\n]+)`")
MAP_REPO_PATH_RE = re.compile(r"^(?:\.agents|ArtSource|Config|Content|docs|Plugins|Source|tools)/")
MAP_PLACEHOLDER_CHARS = set("<>*{}$|")

failures: list[str] = []


def fail(rule: str, where: str, msg: str) -> None:
    failures.append(f"[{rule}] {where}: {msg}")


def tracked_files() -> list[Path]:
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout
    return [ROOT / p for p in out.decode("utf-8").split("\0") if p and p not in SELF_FILES]


def rel(p: Path) -> str:
    return p.relative_to(ROOT).as_posix()


def read(p: Path) -> str:
    return p.read_text(encoding="utf-8-sig", errors="replace")


def game_path_exists(game_path: str) -> bool:
    obj = game_path[len("/Game/"):].split(".")[0].rstrip("/")
    base = CONTENT / obj
    return base.with_suffix(".uasset").exists() or base.with_suffix(".umap").exists() or base.is_dir()


def check_game_paths(files: list[Path]) -> int:
    n = 0
    for p in files:
        r = rel(p)
        if not (r.startswith("Source/") or r.startswith("tools/")) or p.suffix not in CODE_EXT:
            continue
        for lineno, line in enumerate(read(p).splitlines(), 1):
            for m in GAME_PATH_RE.finditer(line):
                path = m.group(0).rstrip("./")
                nxt = line[m.end():m.end() + 1]
                # Runtime-assembled names: "/Game/Art/SM_{name}", "/Game/X/MI_Ashen_*", "/Game/X/" + Name
                if nxt in ("{", "*", "%") or path.endswith("_") or path in ALLOW_MISSING_GAME_PATHS:
                    continue
                n += 1
                if not game_path_exists(path):
                    fail("game-path", f"{r}:{lineno}", f"{path} has no matching asset or folder under Content/")
    return n


def check_machine_paths(files: list[Path]) -> None:
    for p in files:
        r = rel(p)
        if not r.startswith(("Source/", "tools/", "Config/")) or p.suffix not in CODE_EXT:
            continue
        for lineno, line in enumerate(read(p).splitlines(), 1):
            m = DRIVE_PATH_RE.search(line)
            if m:
                fail("machine-path", f"{r}:{lineno}", f"absolute path '{line[m.start():m.start() + 40].strip()}' "
                     "- use tools/ashen_paths.py / tools/AshenEnv.ps1")


def check_socket_writers(files: list[Path]) -> None:
    for p in files:
        r = rel(p)
        if p.suffix == ".py" and r != SOCKET_WRITER_PY:
            regex = PY_SOCKET_WRITE_RE
        elif p.suffix in (".cpp", ".h") and r != SOCKET_WRITER_CPP:
            regex = CPP_SOCKET_WRITE_RE
        else:
            continue
        for lineno, line in enumerate(read(p).splitlines(), 1):
            if regex.search(line) and not line.lstrip().startswith(("//", "#")) and "static bool" not in line:
                fail("socket-writer", f"{r}:{lineno}", f"socket write outside {SOCKET_WRITER_PY}")


def check_catalog_refs(tracked: set[str]) -> int:
    import json

    sources_doc = ROOT / "docs" / "ASSET_SOURCES.md"
    listed = read(sources_doc) if sources_doc.exists() else ""
    n = 0
    for cat in ("Config/Equipment/GearCatalog.json", "tools/pipeline/socket_contract.json"):
        try:
            data = json.loads(read(ROOT / cat))
        except (OSError, ValueError) as e:
            fail("catalog-ref", cat, f"cannot read/parse: {e}")
            continue

        def walk(node, key_path):
            nonlocal n
            if isinstance(node, dict):
                for k, v in node.items():
                    walk(v, f"{key_path}.{k}")
            elif isinstance(node, list):
                for i, v in enumerate(node):
                    walk(v, f"{key_path}[{i}]")
            elif isinstance(node, str):
                if node.startswith("/Game/"):
                    n += 1
                    if not game_path_exists(node):
                        fail("catalog-ref", f"{cat} {key_path}", f"{node} not found under Content/")
                elif re.match(r"^(ArtSource|Content|Config|tools|docs)/[^ ]+\.[A-Za-z0-9]+$", node):
                    n += 1
                    if node not in tracked and f"`{node}`" not in listed:
                        fail("catalog-ref", f"{cat} {key_path}",
                             f"{node} is not in git and not listed in docs/ASSET_SOURCES.md")

        walk(data, "")
    return n


def check_python_syntax(files: list[Path]) -> int:
    n = 0
    for p in files:
        if p.suffix != ".py":
            continue
        n += 1
        with warnings.catch_warnings():
            warnings.simplefilter("error", SyntaxWarning)
            try:
                compile(read(p), rel(p), "exec", dont_inherit=True)
            except (SyntaxError, SyntaxWarning) as e:
                fail("python-syntax", rel(p), f"{type(e).__name__}: {e}")
    return n


def check_test_list(files: list[Path]) -> int:
    manifests = [
        ("tools/expected_tests.txt", ROOT / "tools" / "expected_tests.txt"),
        ("tools/expected_render_tests.txt", ROOT / "tools" / "expected_render_tests.txt"),
    ]
    defined = set()
    for p in files:
        if p.suffix == ".cpp" and rel(p).startswith("Source/"):
            defined.update(m.group(1) for m in TEST_DEF_RE.finditer(read(p)))

    seen_prefixes: set[str] = set()
    seen_names: set[str] = set()
    total = 0

    for label, expected_file in manifests:
        if not expected_file.exists():
            fail("test-list", label, "missing")
            continue
        expected, prefixes = [], []
        for line in read(expected_file).splitlines():
            line = line.strip()
            if line.startswith("# filter:"):
                prefixes = [s.strip() + "." for s in line.split(":", 1)[1].split("+") if s.strip()]
            elif line and not line.startswith("#"):
                expected.append(line)
        if not prefixes:
            fail("test-list", label, "no '# filter: A+B' line")
            continue
        for pref in prefixes:
            if pref in seen_prefixes:
                fail("test-list", label, f"overlapping filter prefix '{pref}' across manifests")
            seen_prefixes.add(pref)
        dupes = {t for t in expected if expected.count(t) > 1}
        if dupes:
            fail("test-list", label, f"duplicate names: {sorted(dupes)}")
        overlap = sorted(set(expected) & seen_names)
        if overlap:
            fail("test-list", label, f"listed in multiple manifests: {overlap}")
        seen_names.update(expected)
        in_filter = {t for t in defined if t.startswith(tuple(prefixes))}
        for t in sorted(in_filter - set(expected)):
            fail("test-list", label, f"test defined in Source/ but not listed: {t}")
        for t in sorted(set(expected) - in_filter):
            fail("test-list", label, f"listed but not defined in Source/: {t}")
        total += len(in_filter)
    return total


def check_no_retracked(tracked: set[str]) -> None:
    for prefix, why in FORBIDDEN_TRACKED_PREFIXES.items():
        bad = sorted(t for t in tracked if t.startswith(prefix))
        if bad:
            fail("no-retrack", prefix, f"{len(bad)} tracked file(s), e.g. {bad[0]} - {why}")


def check_doc_links(files: list[Path], tracked: set[str]) -> int:
    n = 0
    for p in files:
        r = rel(p)
        if (p.suffix not in DOC_EXT or r in ALLOW_DOC_LINK_HISTORY
                or any(r.startswith(pre) for pre in ALLOW_DOC_LINK_HISTORY_PREFIXES)):
            continue
        for lineno, line in enumerate(read(p).splitlines(), 1):
            for m in DOC_LINK_RE.finditer(line):
                n += 1
                if m.group(0) not in tracked:
                    fail("doc-link", f"{r}:{lineno}", f"{m.group(0)} is not a tracked file (moved or deleted?)")
    return n


def check_codebase_map(tracked: set[str]) -> int:
    map_file = ROOT / CODEBASE_MAP
    if not map_file.exists():
        fail("codebase-map", CODEBASE_MAP, "missing")
        return 0
    text = read(map_file)
    sources_doc = ROOT / "docs" / "ASSET_SOURCES.md"
    listed = read(sources_doc) if sources_doc.exists() else ""
    known = tracked | SELF_FILES  # the map may name the checker itself
    folders = {f.rsplit("/", i)[0] for f in known for i in range(1, f.count("/") + 1)}
    n = 0
    for lineno, line in enumerate(text.splitlines(), 1):
        for span in BACKTICK_RE.findall(line):
            for token in span.split():
                token = token.replace("\\", "/").rstrip(".,;:)")
                if token.startswith("./"):
                    token = token[2:]
                is_game = token.startswith("/Game/")
                if not (is_game or MAP_REPO_PATH_RE.match(token)) or MAP_PLACEHOLDER_CHARS & set(token):
                    continue
                n += 1
                if is_game:
                    if not game_path_exists(token.rstrip("/")):
                        fail("codebase-map", f"{CODEBASE_MAP}:{lineno}", f"{token} has no asset or folder under Content/")
                    continue
                path = token.rstrip("/")
                if path not in known and path not in folders and f"`{path}`" not in listed:
                    fail("codebase-map", f"{CODEBASE_MAP}:{lineno}",
                         f"{token} is not a tracked file or folder (and not listed in docs/ASSET_SOURCES.md)")
    for header in sorted(t for t in known if re.match(r"^Source/[^/]+/Public/.+\.h$", t)):
        n += 1
        stem = header.rsplit("/", 1)[1][:-2]
        if not re.search(rf"(?<![A-Za-z0-9_]){re.escape(stem)}(?![A-Za-z0-9_])", text):
            fail("codebase-map", CODEBASE_MAP, f"public header {header} is never named - add one line for it")
    return n


def main() -> int:
    files = [p for p in tracked_files() if p.is_file()]
    tracked = {rel(p) for p in files}
    counts = {
        "game-path refs": check_game_paths(files),
        "catalog refs": check_catalog_refs(tracked),
        "python files": check_python_syntax(files),
        "listed tests": check_test_list(files),
        "doc links": check_doc_links(files, tracked),
        "codebase-map refs": check_codebase_map(tracked),
    }
    check_machine_paths(files)
    check_socket_writers(files)
    check_no_retracked(tracked)

    # A check that inspected nothing proves nothing.
    for name, count in counts.items():
        if count == 0:
            fail("self-check", name, "0 items inspected - checker is broken or repo layout changed")

    if failures:
        print(f"[CHECK_REPO] FAIL - {len(failures)} problem(s):")
        for f in failures:
            print("  " + f)
        return 1
    print("[CHECK_REPO] OK - " + ", ".join(f"{v} {k}" for k, v in counts.items()) + ", 0 problems")
    return 0


if __name__ == "__main__":
    sys.exit(main())
