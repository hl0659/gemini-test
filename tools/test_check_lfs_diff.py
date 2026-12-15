#!/usr/bin/env python3
"""Self-test for tools/check_lfs_diff.py: proves every pass AND every failure path (AGENTS honesty rule 4).

Each scenario builds an isolated throwaway git repo (deleted automatically), runs the real checker as a subprocess
with that repo as cwd, and asserts the exact exit code (0 pass / 1 violation / 2 cannot-run) plus the offending path.
No git-lfs binary is needed: pointers are written by hand and the repo's lfs filter is neutralised so `git add`
stores the bytes we wrote.  Run: python tools/test_check_lfs_diff.py   (CI runs it before check_lfs_diff.py)
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
CHECKER = HERE / "check_lfs_diff.py"
sys.path.insert(0, str(HERE))
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)
import check_lfs_diff as cld  # noqa: E402  (parser unit tests + real .gitattributes check)

ATTRS = """# test attributes
*.uasset filter=lfs diff=lfs merge=lfs -text
*.png filter=lfs diff=lfs merge=lfs -text
*.fbx filter=lfs diff=lfs merge=lfs -text
Content/Anchored/*.bin filter=lfs diff=lfs merge=lfs -text
*.txt text
ThirdParty/*.png -filter
"""
RAW_SMALL = b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + bytes(range(64))        # raw binary, < 1 KiB
RAW_BIG = b"\x89PNG\r\n\x1a\n" + bytes((i * 7) % 256 for i in range(5000))  # raw binary, > 1 KiB


def pointer(seed: str = "a", size: int = 12345) -> bytes:
    oid = hashlib.sha256(seed.encode()).hexdigest()
    return f"version https://git-lfs.github.com/spec/v1\noid sha256:{oid}\nsize {size}\n".encode()


class Repo:
    def __init__(self, root: Path):
        self.root = root
        self.env = {**os.environ, "GIT_CONFIG_NOSYSTEM": "1", "GIT_CONFIG_GLOBAL": os.devnull,
                    "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@t", "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@t"}
        self.git("init", "-q", "-b", "main")
        for k, v in (("filter.lfs.clean", "cat"), ("filter.lfs.smudge", "cat"), ("filter.lfs.required", "false"),
                     ("core.autocrlf", "false"), ("commit.gpgsign", "false")):
            self.git("config", k, v)

    def git(self, *a: str) -> str:
        r = subprocess.run(["git", *a], cwd=self.root, env=self.env, capture_output=True, **hidden_popen_kwargs())
        if r.returncode != 0:
            raise RuntimeError(f"git {a} failed: {r.stderr.decode(errors='replace')}")
        return r.stdout.decode(errors="replace").strip()

    def write(self, rel: str, data: bytes) -> None:
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)

    def commit(self, msg: str, files: dict[str, bytes] | None = None, delete: tuple[str, ...] = ()) -> str:
        for rel, data in (files or {}).items():
            self.write(rel, data)
        for rel in delete:
            self.git("rm", "-q", "--", rel)
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", msg)
        return self.git("rev-parse", "HEAD")

    def check(self, *args: str) -> tuple[int, str]:
        r = subprocess.run([sys.executable, str(CHECKER), *args], cwd=self.root, env=self.env, capture_output=True,
                           encoding="utf-8", errors="replace", **hidden_popen_kwargs())
        return r.returncode, r.stdout + r.stderr


problems: list[str] = []
ran = 0


def expect(name: str, got: tuple[int, str], code: int, *needles: str) -> None:
    global ran
    ran += 1
    rc, out = got
    missing = [n for n in needles if n not in out]
    if rc != code or missing:
        problems.append(f"{name}: expected exit {code}, got {rc}; missing text {missing}\n    " + out.strip().replace("\n", "\n    "))


def scenario(fn):
    with tempfile.TemporaryDirectory(prefix="check_lfs_diff_selftest_") as td:
        repo = Repo(Path(td))
        repo.commit("base", {".gitattributes": ATTRS.encode(), "README.txt": b"hi\n"})
        fn(repo)


def s_valid_pointer(r: Repo):
    r.commit("add", {"Content/A.uasset": pointer("1"), "Art/B.png": pointer("2", 99), "Art/C.fbx": pointer("3", 1)})
    expect("a: valid pointers pass", r.check("--base", "HEAD~1", "--head", "HEAD"), 0, "3 valid pointer(s)", "0 problems")


def s_raw(r: Repo):
    r.commit("raw big uasset", {"Content/Big.uasset": RAW_BIG})
    expect("b1: raw >1KiB .uasset fails", r.check("--base", "HEAD~1"), 1, "Content/Big.uasset", "raw blob")
    r.commit("raw small png", {"Art/Small.png": RAW_SMALL})
    expect("b2: raw <1KiB binary .png fails (content check, not only size)", r.check("--base", "HEAD~1"), 1, "Art/Small.png", "not text")
    r.commit("raw text posing as png", {"Art/Fake.png": b"just some text\n"})
    expect("b3: small raw text at LFS path fails", r.check("--base", "HEAD~1"), 1, "Art/Fake.png", "not an LFS pointer")
    r.commit("anchored pattern", {"Content/Anchored/x.bin": RAW_SMALL})
    expect("b4: path-anchored pattern (Content/Anchored/*.bin) is read from .gitattributes", r.check("--base", "HEAD~1"), 1, "Content/Anchored/x.bin")
    r.commit("mixed", {"Art/Good.png": pointer("g"), "Art/Bad.png": RAW_BIG})
    rc, out = r.check("--base", "HEAD~1")
    expect("b5: one bad among good fails and names only the bad", (rc, out), 1, "Art/Bad.png", "1 problem(s)")
    if "Art/Good.png:" in out:
        problems.append("b5: valid pointer was reported as a problem")


def s_malformed(r: Repo):
    oid = hashlib.sha256(b"x").hexdigest()
    ver = "version https://git-lfs.github.com/spec/v1\n"
    cases = {
        "truncated-no-size": f"{ver}oid sha256:{oid}\n",
        "truncated-no-newline": f"{ver}oid sha256:{oid}\nsize 12",
        "truncated-mid-oid": f"{ver}oid sha256:{oid[:20]}",
        "short-oid": f"{ver}oid sha256:{oid[:63]}\nsize 1\n",
        "uppercase-oid": f"{ver}oid sha256:{oid.upper()}\nsize 1\n",
        "wrong-version": f"version https://git-lfs.github.com/spec/v2\noid sha256:{oid}\nsize 1\n",
        "non-numeric-size": f"{ver}oid sha256:{oid}\nsize abc\n",
        "extra-line": f"{ver}oid sha256:{oid}\nsize 1\nhello world\n",
        "crlf": f"{ver}oid sha256:{oid}\nsize 1\n".replace("\n", "\r\n"),
        "wrong-order": f"{ver}size 1\noid sha256:{oid}\n",
        "duplicate-oid": f"{ver}oid sha256:{oid}\noid sha256:{oid}\nsize 1\n",
        "bare-version-only": ver,
        "no-oid": f"{ver}size 1\n",
    }
    for label, body in cases.items():
        r.commit(label, {f"Art/{label}.png": body.encode()})
        expect(f"c: malformed pointer '{label}' fails", r.check("--base", "HEAD~1"), 1, f"Art/{label}.png")


def s_legacy_untouched(r: Repo):
    r.commit("legacy raw binaries pre-exist", {"Legacy/old.uasset": RAW_BIG, "Legacy/old.png": RAW_SMALL})
    r.commit("unrelated + good pointer", {"Content/New.uasset": pointer("n"), "notes.txt": b"x\n"})
    expect("d: untouched legacy raw binaries are ignored (going-forward)", r.check("--base", "HEAD~1"), 0, "1 valid pointer(s)", "0 problems")
    expect("d2: still ignored with a wider range base", r.check("--base", "HEAD~1", "--head", "HEAD"), 0, "0 problems")
    r.commit("touch legacy", {"Legacy/old.uasset": RAW_BIG + b"changed"})
    expect("d3: MODIFYING a legacy raw binary is flagged", r.check("--base", "HEAD~1"), 1, "Legacy/old.uasset")


def s_delete(r: Repo):
    r.commit("legacy", {"Legacy/old.uasset": RAW_BIG})
    r.commit("delete it", delete=("Legacy/old.uasset",))
    expect("e: deleting a legacy raw binary passes", r.check("--base", "HEAD~1"), 0, "0 added/modified", "0 problems")


def s_spaces(r: Repo):
    r.commit("spaces ok", {"Art/My Hero Sword (v2).png": pointer("s"), "Content/Új mappa/pajzs ü.uasset": pointer("u")})
    expect("f1: spaces/unicode names, valid pointers pass", r.check("--base", "HEAD~1"), 0, "2 valid pointer(s)")
    r.commit("spaces bad", {"Art/My Bad Shield (v3).png": RAW_BIG})
    expect("f2: spaces in name, raw binary fails with intact path", r.check("--base", "HEAD~1"), 1, "Art/My Bad Shield (v3).png")


def s_rename(r: Repo):
    r.commit("legacy", {"Legacy/old.uasset": RAW_BIG, "misc/data.dat": RAW_BIG[:3000]})
    r.git("mv", "Legacy/old.uasset", "Legacy/old renamed.uasset")
    r.commit("pure rename of legacy raw inside LFS space")
    expect("g1: verbatim rename of legacy raw binary passes (no new bytes), reported", r.check("--base", "HEAD~1"), 0,
           "1 verbatim legacy rename(s) skipped", "0 problems")
    r.git("mv", "misc/data.dat", "misc/data.png")
    r.commit("raw file renamed INTO an LFS pattern")
    expect("g2: raw blob renamed into an LFS pattern fails", r.check("--base", "HEAD~1"), 1, "misc/data.png")
    r.commit("rename + edit", {"Legacy/old renamed.uasset": RAW_BIG + b"edit"})
    r.git("mv", "Legacy/old renamed.uasset", "Legacy/old edited.uasset")
    r.commit("rename after edit")
    expect("g3: edited-and-renamed legacy raw binary fails", r.check("--base", "HEAD~2"), 1, "Legacy/old edited.uasset")


def s_empty(r: Repo):
    r.commit("empty files", {"Art/empty.png": b"", "Content/empty.uasset": b""})
    expect("h: 0-byte file at an LFS path is accepted explicitly (git-lfs never pointerizes empty files)",
           r.check("--base", "HEAD~1"), 0, "2 empty", "0 problems")


def s_bad_refs(r: Repo):
    r.commit("c", {"Art/a.png": pointer("a")})
    expect("i1: unknown --base fails closed", r.check("--base", "no-such-ref"), 2, "CANNOT RUN", "no-such-ref")
    expect("i2: unknown --head fails closed", r.check("--base", "HEAD~1", "--head", "no-such-ref"), 2, "CANNOT RUN")
    expect("i3: --staged with --base is rejected", r.check("--staged", "--base", "HEAD"), 2, "CANNOT RUN")
    r.commit("remove attrs", delete=(".gitattributes",))
    expect("i4: missing .gitattributes at head fails closed", r.check("--base", "HEAD~1"), 2, "CANNOT RUN", ".gitattributes")
    r.commit("attrs w/o lfs", {".gitattributes": b"*.txt text\n"})
    expect("i5: .gitattributes without any filter=lfs fails closed (never passes by inspecting nothing)",
           r.check("--base", "HEAD~1"), 2, "no `filter=lfs` patterns")
    r.commit("nested attrs", {".gitattributes": ATTRS.encode(), "Sub/.gitattributes": b"*.png filter=lfs\n"})
    expect("i6: nested .gitattributes with filter=lfs fails closed", r.check("--base", "HEAD~1"), 2, "nested Sub/.gitattributes")
    r.commit("nested attrs, comment only", {"Sub/.gitattributes": b"# *.png filter=lfs is disabled here\n*.txt text\n"})
    expect("i7: a commented-out filter=lfs in a nested .gitattributes is ignored", r.check("--base", "HEAD~1"), 0, "0 problems")


def s_optout_and_nonlfs(r: Repo):
    r.commit("optouts", {"ThirdParty/vendor.png": RAW_BIG, "docs/readme.txt": RAW_BIG, "tools/blob.bin": RAW_BIG})
    expect("j: -filter opt-out lines and non-LFS extensions are not inspected", r.check("--base", "HEAD~1"), 0, "0 match .gitattributes", "0 problems")
    r.commit("uppercase ext", {"Art/Shout.PNG": RAW_BIG})
    expect("j2: pattern match is case-insensitive (raw .PNG is flagged)", r.check("--base", "HEAD~1"), 1, "Art/Shout.PNG")


def s_staged(r: Repo):
    expect("k1: nothing staged passes with an explicit 0-file report", r.check("--staged"), 0, "0 added/modified", "0 problems")
    r.write("Art/staged.png", RAW_BIG)
    r.git("add", "Art/staged.png")
    expect("k2: staged raw binary fails", r.check("--staged"), 1, "Art/staged.png")
    r.write("Art/staged.png", pointer("st"))
    r.git("add", "Art/staged.png")
    expect("k3: staged valid pointer passes", r.check("--staged"), 0, "1 valid pointer(s)")
    r.write("Art/staged.png", RAW_BIG)  # unstaged edit must not be judged: only the index counts
    expect("k4: unstaged working-tree edits are ignored (index only)", r.check("--staged"), 0, "1 valid pointer(s)")


def s_defaults_and_merge_base(r: Repo):
    r.commit("legacy raw on main", {"Legacy/old.uasset": RAW_BIG})
    r.git("checkout", "-q", "-b", "feature")
    r.commit("feature adds pointer", {"Content/F.uasset": pointer("f")})
    r.git("checkout", "-q", "main")
    r.commit("main moves on: legacy raw touched on main", {"Legacy/old.uasset": RAW_BIG + b"main edit"})
    r.git("checkout", "-q", "feature")
    expect("l1: three-dot semantics - changes made only on main after the branch point are not blamed on the branch",
           r.check("--base", "main", "--head", "HEAD"), 0, "1 valid pointer(s)", "0 problems")
    expect("l2: default base (merge-base with main) gives the same verdict", r.check(), 0, "1 valid pointer(s)", "[default]")
    r.commit("feature adds raw", {"Content/G.uasset": RAW_BIG})
    expect("l3: default base catches a raw blob added on the branch", r.check(), 1, "Content/G.uasset")
    r.git("checkout", "-q", "main")
    r.commit("main adds raw", {"Content/H.uasset": RAW_BIG})
    expect("l4: on main itself the default inspects the head commit only", r.check(), 1, "Content/H.uasset", "first parent")
    expect("l5: --base empty inspects the whole tree (incl. legacy raw)", r.check("--base", "empty"), 1, "Legacy/old.uasset", "Content/H.uasset")


def s_root_commit() -> None:
    with tempfile.TemporaryDirectory(prefix="check_lfs_diff_selftest_") as td:
        r = Repo(Path(td))
        r.commit("root with raw", {".gitattributes": ATTRS.encode(), "Art/r.png": RAW_BIG})
        expect("m: root commit with default base inspects the root's own files", r.check(), 1, "Art/r.png", "root commit")


def unit_tests() -> None:
    global ran
    rules = cld.parse_lfs_rules(ATTRS)
    cases = [("a/b/c.uasset", True), ("x.PNG", True), ("ThirdParty/x.png", False), ("Other/ThirdParty/x.png", True),
             ("Content/Anchored/y.bin", True), ("Content/y.bin", False), ("Content/Anchored/deep/y.bin", False), ("README.txt", False)]
    for path, want in cases:
        ran += 1
        if cld.is_lfs_path(rules, path) != want:
            problems.append(f"unit: is_lfs_path({path!r}) should be {want}")
    # single source of truth: the real repo .gitattributes must drive the match, not a list in the checker.
    real = (HERE.parent / ".gitattributes").read_text(encoding="utf-8")
    real_rules = cld.parse_lfs_rules(real)
    for path in ("Content/Foo/SM_Bar.uasset", "Content/Maps/L_X.umap", "ArtSource/Gear/x.fbx", "docs/img/shot.png"):
        ran += 1
        if not cld.is_lfs_path(real_rules, path):
            problems.append(f"unit: real .gitattributes should mark {path} as LFS")
    for path in ("tools/check_lfs_diff.py", "Config/DefaultGame.ini", "docs/ROADMAP.md"):
        ran += 1
        if cld.is_lfs_path(real_rules, path):
            problems.append(f"unit: real .gitattributes should not mark {path} as LFS")
    ran += 1
    if cld.pointer_problem(pointer("z")) is not None:
        problems.append("unit: canonical pointer rejected")


def main() -> int:
    unit_tests()
    for fn in (s_valid_pointer, s_raw, s_malformed, s_legacy_untouched, s_delete, s_spaces, s_rename, s_empty, s_bad_refs,
               s_optout_and_nonlfs, s_staged, s_defaults_and_merge_base):
        scenario(fn)
    s_root_commit()
    if ran < 60:  # a self-test that stopped asserting proves nothing
        problems.append(f"only {ran} assertions ran - expected >= 60")
    if problems:
        print(f"[CHECK_LFS_DIFF_SELFTEST] FAIL - {len(problems)} problem(s)")
        for p in problems:
            print("  " + p.replace("\n", "\n  "))
        return 1
    print(f"[CHECK_LFS_DIFF_SELFTEST] OK - {ran} assertions: pass paths exit 0, every failure path exits non-zero "
          "(1 = violation, 2 = cannot run)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
