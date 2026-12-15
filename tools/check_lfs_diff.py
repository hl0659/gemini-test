#!/usr/bin/env python3
"""Diff-based Git LFS pointer guard (INFRA #3 follow-up). Runs anywhere git + python run; needs no git-lfs binary,
no LFS bandwidth (CI checks out with `lfs: false`) and no UE.

    python tools/check_lfs_diff.py --base <ref> --head <ref>     # commit range (CI)
    python tools/check_lfs_diff.py --staged                      # index vs HEAD (local pre-commit)
    python tools/check_lfs_diff.py                               # head=HEAD, base=merge-base with origin/main|main

What it checks (going-forward only):
  * LFS patterns come from `.gitattributes` (`filter=lfs`) as stored at <head> (or in the index for --staged).
    Nothing is hard-coded here. Later lines win, so `-filter` / `filter=other` lines opt paths out. Matching is
    case-insensitive on purpose (a raw `.PNG` is as bad as a raw `.png`). Only the root `.gitattributes` is read;
    a nested `.gitattributes` that mentions `filter=lfs` fails closed (unsupported) instead of being ignored.
  * Only files Added / Modified / Renamed / type-changed between merge-base(base, head) and head are inspected;
    deletions and untouched legacy raw binaries are never looked at. Exception: a pure rename (100% identical
    content) from a path that was already LFS-matched moves no new bytes and is skipped, and counted in the summary.
  * Each inspected blob is read from git's object store (never the working tree) and must be a strict LFS v1 pointer:
    `version https://git-lfs.github.com/spec/v1`, `oid sha256:<64 lowercase hex>`, `size <int>`, LF endings, final
    newline, keys sorted, no stray lines. A raw blob (any size) or a malformed pointer is a violation.
  * A 0-byte blob is accepted: git-lfs never turns an empty file into a pointer, it commits it empty.

Exit codes: 0 = no violations; 1 = violations; 2 = cannot run (bad ref, no .gitattributes, no LFS patterns, ...).
Every "cannot run" case is non-zero: this check fails closed and never passes by inspecting nothing by accident.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)

EMPTY_TREE = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"
MAX_LISTED = 40  # problems printed before "... and N more"
POINTER_MAX_BYTES = 1024  # git-lfs refuses to treat anything bigger as a pointer
POINTER_VERSION = "version https://git-lfs.github.com/spec/v1"
OID_RE = re.compile(r"^oid sha256:[0-9a-f]{64}$")
SIZE_RE = re.compile(r"^size [0-9]+$")
EXT_RE = re.compile(r"^ext-[0-9]+-[a-z0-9]+ sha256:[0-9a-f]{64}$")


class CannotRun(Exception):
    """The check could not be performed (exit 2). Never silently converted into a pass."""


# --------------------------------------------------------------------------- git plumbing
def git(args: list[str], *, input_bytes: bytes | None = None) -> bytes:
    p = subprocess.run(["git", *args], input=input_bytes, capture_output=True, **hidden_popen_kwargs())
    if p.returncode != 0:
        raise CannotRun(f"git {' '.join(args)} failed ({p.returncode}): {p.stderr.decode('utf-8', 'replace').strip()}")
    return p.stdout


def resolve_commit(ref: str, what: str) -> str:
    p = subprocess.run(["git", "rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}"], capture_output=True, text=True, **hidden_popen_kwargs())
    if p.returncode != 0 or not p.stdout.strip():
        raise CannotRun(f"{what} ref '{ref}' does not resolve to a commit "
                        "(shallow clone? use fetch-depth: 0, or pass a ref that exists)")
    return p.stdout.strip()


def resolve_base(base: str | None, head_sha: str) -> tuple[str, str]:
    """Returns (diff_from, description). diff_from is a commit sha or EMPTY_TREE."""
    if base is not None:
        if base.lower() == "empty":
            return EMPTY_TREE, "empty tree (every file in head is inspected)"
        b = resolve_commit(base, "--base")
        mb = subprocess.run(["git", "merge-base", b, head_sha], capture_output=True, text=True, **hidden_popen_kwargs())
        if mb.returncode != 0 or not mb.stdout.strip():
            raise CannotRun(f"no merge-base between --base '{base}' and head {head_sha[:10]} "
                            "(unrelated histories or shallow clone)")
        return mb.stdout.strip(), f"merge-base({base}, head)"
    for cand in ("origin/main", "main"):
        p = subprocess.run(["git", "rev-parse", "--verify", "--quiet", f"{cand}^{{commit}}"], capture_output=True, text=True, **hidden_popen_kwargs())
        if p.returncode == 0 and p.stdout.strip():
            mb = subprocess.run(["git", "merge-base", p.stdout.strip(), head_sha], capture_output=True, text=True, **hidden_popen_kwargs())
            if mb.returncode == 0 and mb.stdout.strip() and mb.stdout.strip() != head_sha:
                return mb.stdout.strip(), f"merge-base({cand}, head) [default]"
            break  # head is on/behind that branch: inspect just the head commit below
    parent = subprocess.run(["git", "rev-parse", "--verify", "--quiet", f"{head_sha}^"], capture_output=True, text=True, **hidden_popen_kwargs())
    if parent.returncode == 0 and parent.stdout.strip():
        return parent.stdout.strip(), "head's first parent [default: head is not ahead of main]"
    return EMPTY_TREE, "empty tree [default: head is a root commit]"


# --------------------------------------------------------------------------- .gitattributes
@dataclass
class Rule:
    regex: re.Pattern[str]
    lfs: bool
    text: str


def glob_to_regex(pat: str) -> re.Pattern[str]:
    """gitattributes pattern -> regex over a repo-relative '/'-separated path (root .gitattributes only)."""
    anchored = pat.startswith("/")
    if anchored:
        pat = pat[1:]
    dir_only = pat.endswith("/")
    pat = pat.rstrip("/")
    anchored = anchored or "/" in pat
    out, i = [], 0
    while i < len(pat):
        c = pat[i]
        if c == "*":
            if pat.startswith("**", i):
                j = i + 2
                if pat.startswith("/", j):
                    out.append("(?:.*/)?")
                    i = j + 1
                    continue
                out.append(".*")
                i = j
                continue
            out.append("[^/]*")
        elif c == "?":
            out.append("[^/]")
        elif c == "[":
            j = pat.find("]", i + 2)
            if j == -1:
                out.append(re.escape(c))
            else:
                body = pat[i + 1:j]
                if body.startswith("!"):
                    body = "^" + body[1:]
                out.append("[" + body.replace("\\", "\\\\") + "]")
                i = j
        elif c == "\\" and i + 1 < len(pat):
            i += 1
            out.append(re.escape(pat[i]))
        else:
            out.append(re.escape(c))
        i += 1
    body = "".join(out)
    prefix = "" if anchored else "(?:.*/)?"
    suffix = "/.*" if dir_only else ""
    return re.compile(f"^{prefix}{body}{suffix}$", re.IGNORECASE)


def parse_lfs_rules(text: str) -> list[Rule]:
    rules: list[Rule] = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        pattern, attrs = parts[0], parts[1:]
        verdict: bool | None = None
        for a in attrs:  # attribute order inside one line: last one wins
            if a == "filter=lfs":
                verdict = True
            elif a in ("-filter", "!filter") or a.startswith("filter="):
                verdict = False
        if verdict is not None:
            rules.append(Rule(glob_to_regex(pattern), verdict, line))
    return rules


def is_lfs_path(rules: list[Rule], path: str) -> bool:
    state = False
    for r in rules:
        if r.regex.match(path):
            state = r.lfs
    return state


def read_attributes(head_sha: str | None) -> str:
    """The .gitattributes as stored at head (or in the index when head_sha is None)."""
    spec = f"{head_sha}:.gitattributes" if head_sha else ":.gitattributes"
    try:
        return git(["show", spec]).decode("utf-8", "replace")
    except CannotRun as e:
        raise CannotRun(f"cannot read .gitattributes at {spec[:-len('.gitattributes')] or 'index'}: {e}") from e


def reject_nested_attributes(tree: str | None) -> None:
    """tree = head sha, or None for the index. Fails closed when a nested .gitattributes also sets filter=lfs."""
    if tree is None:
        names = git(["ls-files", "-z", "--cached", "--full-name"]).decode("utf-8", "replace").split("\0")
    else:
        names = git(["ls-tree", "-r", "-z", "--name-only", tree]).decode("utf-8", "replace").split("\0")
    for n in names:
        if n.endswith("/.gitattributes"):
            body = git(["show", f"{tree}:{n}" if tree else f":{n}"]).decode("utf-8", "replace")
            if any(r.lfs for r in parse_lfs_rules(body)):  # parser ignores comments and blank lines
                raise CannotRun(f"nested {n} sets filter=lfs; only the root .gitattributes is supported")


# --------------------------------------------------------------------------- pointer validation
def pointer_problem(blob: bytes) -> str | None:
    """None when `blob` is a strict LFS v1 pointer, else a one-line reason."""
    if len(blob) == 0:
        return None  # handled by the caller as an explicit empty-file case
    if len(blob) > POINTER_MAX_BYTES:
        return f"raw blob, {len(blob)} bytes (an LFS pointer is < {POINTER_MAX_BYTES} bytes)"
    try:
        text = blob.decode("utf-8")
    except UnicodeDecodeError:
        return f"raw binary blob, {len(blob)} bytes (not text, not an LFS pointer)"
    if "\r" in text:
        return "pointer has CR/CRLF line endings (must be LF)"
    if not text.endswith("\n"):
        return "pointer is truncated / has no final newline"
    lines = text[:-1].split("\n")
    if lines[0] != POINTER_VERSION:
        return f"first line is not '{POINTER_VERSION}' (got {lines[0][:60]!r}) - not an LFS pointer"
    oid = size = None
    keys: list[str] = []
    for ln in lines[1:]:
        key = ln.split(" ", 1)[0]
        keys.append(key)
        if OID_RE.match(ln):
            oid = ln
        elif SIZE_RE.match(ln):
            size = ln
        elif not EXT_RE.match(ln):
            return f"unexpected or malformed pointer line {ln[:60]!r}"
    if oid is None:
        return "pointer has no valid 'oid sha256:<64 lowercase hex>' line"
    if size is None:
        return "pointer has no valid 'size <bytes>' line"
    if keys.count("oid") != 1 or keys.count("size") != 1:
        return "pointer has duplicate oid/size lines"
    if keys != sorted(keys):
        return "pointer keys are not in alphabetical order"
    return None


# --------------------------------------------------------------------------- diff
@dataclass
class Entry:
    status: str      # A M R T
    old_mode: str
    new_mode: str
    old_sha: str
    new_sha: str
    path: str
    old_path: str | None = None


def changed_entries(diff_from: str, head_sha: str | None) -> list[Entry]:
    flags = ["--raw", "-z", "-M", "--no-ext-diff", "--no-textconv", "--diff-filter=AMRT"]
    cmd = ["diff", "--cached", *flags, diff_from] if head_sha is None else ["diff", *flags, diff_from, head_sha]
    toks = git(cmd).decode("utf-8", "surrogateescape").split("\0")
    out, i = [], 0
    while i < len(toks) and toks[i]:
        meta = toks[i]
        if not meta.startswith(":"):
            raise CannotRun(f"unparseable git diff --raw output near {meta[:80]!r}")
        om, nm, osha, nsha, status = meta[1:].split(" ")
        if status[0] in "RC":
            out.append(Entry(status[0], om, nm, osha, nsha, toks[i + 2], toks[i + 1]))
            i += 3
        else:
            out.append(Entry(status[0], om, nm, osha, nsha, toks[i + 1]))
            i += 2
    return out


def read_small_blobs(shas: list[str]) -> tuple[dict[str, int], dict[str, bytes]]:
    """sizes for every sha; contents only for those <= POINTER_MAX_BYTES (large ones are never downloaded)."""
    sizes: dict[str, int] = {}
    uniq = sorted(set(shas))
    if not uniq:
        return sizes, {}
    chk = git(["cat-file", "--batch-check"], input_bytes=("\n".join(uniq) + "\n").encode()).decode().splitlines()
    for sha, line in zip(uniq, chk):
        f = line.split(" ")
        if len(f) != 3 or f[1] != "blob":
            raise CannotRun(f"object {sha} is not a readable blob in this clone ({line})")
        sizes[sha] = int(f[2])
    small = [s for s in uniq if 0 < sizes[s] <= POINTER_MAX_BYTES]
    contents: dict[str, bytes] = {}
    if small:
        buf = git(["cat-file", "--batch"], input_bytes=("\n".join(small) + "\n").encode())
        pos = 0
        for sha in small:
            nl = buf.index(b"\n", pos)
            hdr = buf[pos:nl].split(b" ")
            n = int(hdr[2])
            contents[sha] = buf[nl + 1:nl + 1 + n]
            pos = nl + 1 + n + 1
    return sizes, contents


def lfs_matched_old(rules: list[Rule], e: Entry) -> bool:
    return e.old_path is not None and is_lfs_path(rules, e.old_path)


def run(args: argparse.Namespace) -> int:
    os.chdir(git(["rev-parse", "--show-toplevel"]).decode("utf-8", "surrogateescape").strip())  # also proves "inside a repo"
    if args.staged:
        head_sha = None
        base_desc = "index vs HEAD"
        has_head = subprocess.run(["git", "rev-parse", "--verify", "--quiet", "HEAD^{commit}"], capture_output=True, **hidden_popen_kwargs()).returncode == 0
        diff_from = "HEAD" if has_head else EMPTY_TREE
        attr_text = read_attributes(None)
        reject_nested_attributes(None)
        head_label = "index"
    else:
        head_sha = resolve_commit(args.head, "--head")
        diff_from, base_desc = resolve_base(args.base, head_sha)
        attr_text = read_attributes(head_sha)
        reject_nested_attributes(head_sha)
        head_label = head_sha[:10]
    rules = parse_lfs_rules(attr_text)
    if not any(r.lfs for r in rules):
        raise CannotRun(".gitattributes defines no `filter=lfs` patterns - nothing to enforce (refusing to pass)")

    entries = changed_entries(diff_from, head_sha)
    matched = [e for e in entries if is_lfs_path(rules, e.path)]
    problems: list[str] = []
    skipped_renames = 0
    to_check: list[Entry] = []
    for e in matched:
        if e.status == "R" and e.old_sha == e.new_sha and lfs_matched_old(rules, e):
            skipped_renames += 1  # legacy content moved verbatim inside LFS-matched space: no new bytes enter git
            continue
        if e.new_mode == "160000":
            problems.append(f"{e.path}: submodule/gitlink at an LFS-tracked path")
            continue
        to_check.append(e)
    sizes, contents = read_small_blobs([e.new_sha for e in to_check])
    pointers = empties = 0
    for e in sorted(to_check, key=lambda x: x.path):
        size = sizes[e.new_sha]
        if size == 0:
            empties += 1  # git-lfs commits empty files as empty blobs, not pointers
            continue
        why = f"raw blob, {size} bytes (not an LFS pointer)" if size > POINTER_MAX_BYTES else pointer_problem(contents[e.new_sha])
        if why:
            problems.append(f"{e.path}: {why}")
        else:
            pointers += 1
    if args.verbose:
        for e in entries:
            print(f"  {e.status} {'LFS' if is_lfs_path(rules, e.path) else '   '} {e.path}")
    summary = (f"base={base_desc} -> {diff_from[:10]}, head={head_label}: {len(entries)} added/modified/renamed file(s) in diff, "
               f"{len(matched)} match .gitattributes LFS patterns ({len(rules)} rule lines): {pointers} valid pointer(s), "
               f"{empties} empty, {skipped_renames} verbatim legacy rename(s) skipped")
    if problems:
        print(f"[CHECK_LFS_DIFF] FAIL - {len(problems)} problem(s); {summary}")
        for p in problems[:MAX_LISTED]:
            print("  " + p)
        if len(problems) > MAX_LISTED:
            print(f"  ... and {len(problems) - MAX_LISTED} more (the exit code already reflects all of them)")
        print("  Fix: install git-lfs (`git lfs install`), re-add the file(s) so the clean filter runs "
              "(`git add --renormalize <path>`), amend the commit.")
        return 1
    print(f"[CHECK_LFS_DIFF] OK - {summary}, 0 problems")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Fail if a newly added/modified LFS-pattern file is not an LFS pointer.")
    ap.add_argument("--base", help="base ref (diff is taken from merge-base(base, head)); 'empty' = inspect everything. "
                    "Default: merge-base with origin/main or main, else head's parent.")
    ap.add_argument("--head", default="HEAD", help="head ref (default HEAD)")
    ap.add_argument("--staged", action="store_true", help="check the git index (staged changes) against HEAD instead of a range")
    ap.add_argument("--verbose", action="store_true", help="list every file in the diff")
    args = ap.parse_args(argv)
    if args.staged and args.base:
        print("[CHECK_LFS_DIFF] CANNOT RUN - --staged cannot be combined with --base")
        return 2
    try:
        return run(args)
    except CannotRun as e:
        print(f"[CHECK_LFS_DIFF] CANNOT RUN (fail closed) - {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
