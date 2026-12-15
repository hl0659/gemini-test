#!/usr/bin/env python3
"""Self-test for tools/check_repo.py: proves every rule can fail (AGENTS honesty rule 4).

Builds a tiny throwaway repo, checks a clean copy passes, then plants one violation per rule and checks that
exactly that rule fires.  Run: python tools/test_check_repo.py   (CI runs it before check_repo.py)
"""
from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)

CLEAN = {
    "Content/Art/SM_Rock.uasset": "",
    "Source/Game/Private/Thing.cpp": 'static const TCHAR* P = TEXT("/Game/Art/SM_Rock.SM_Rock");\n'
                                      'static const TCHAR* Q = TEXT("/Game/Art/SM_{Name}");\n',
    "Source/Game/Private/Tests/T.cpp": 'IMPLEMENT_SIMPLE_AUTOMATION_TEST(FT, "AshenCombat.A.B", F)\n'
                                        'IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTR, "AshenPIE.Smoke", F)\n',
    "Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp": "auto* S = NewObject<USkeletalMeshSocket>(Sk);\n",
    "tools/ue5_apply_socket_contract.py": "unreal.X.upsert_skeletal_mesh_socket(a)\n",
    "tools/ok.py": "import os\nROOT = os.path.dirname(__file__)\n",
    "tools/expected_tests.txt": "# filter: AshenCombat+AshenWorld\nAshenCombat.A.B\n",
    "tools/expected_render_tests.txt": "# filter: AshenPIE\nAshenPIE.Smoke\n",
    "Config/Equipment/GearCatalog.json": '{"items": [{"m": "/Game/Art/SM_Rock.SM_Rock", "f": "ArtSource/A/x.fbx"}]}',
    "tools/pipeline/socket_contract.json": '{"body": "/Game/Art/SM_Rock"}',
    "docs/ASSET_SOURCES.md": "| `ArtSource/A/x.fbx` | source |\n",
    # doc-link: a real ref, a git-history ref (<rev>:path), a placeholder, a nested docs/ folder of another project,
    # and the devlog (history record) naming a deleted doc must all pass.
    "README.md": "Index: `docs/ASSET_SOURCES.md`. Old: `git show abc123:docs/GONE.md`. Template: `docs/<name>.md`.\n"
                 "Vendored: `Plugins/Foo/docs/README.md`.\n",
    "docs/DEVLOG.md": "- Deleted `docs/OLD_SPEC.md` (git history keeps it).\n",
    # per-branch devlog entries (ALLOW_DOC_LINK_HISTORY_PREFIXES) may also name a doc their branch deleted.
    "docs/devlog/a4-example.md": "- Deleted `docs/OLD_BRANCH_SPEC.md`.\n",
    # codebase-map: tracked file, folder, backslash path, the checker itself, a /Game asset, placeholders, and the
    # one public header named by stem must all pass.
    "Source/Game/Public/Thing.h": "",
    "docs/CODEBASE_MAP.md": "- `Source/Game/Private/Thing.cpp` + `Thing.h` - a thing.\n"
                            "- `tools\\ok.py`, `tools/pipeline/`, `tools/check_repo.py`, `Config/<name>.json`, `tools/*.py`.\n"
                            "- `/Game/Art/SM_Rock`, `/Game/Art/SM_{Name}`.\n",
    # hidden-launch: routed spawns, a spawn named only in a string/comment, -NoNewWindow after a ` continuation,
    # -WindowStyle Hidden, a Start-Process inside a comment block, and `start /b` must all pass.
    "tools/launch_ok.py": "import subprocess\nfrom ashen_paths import hidden_popen_kwargs, ue_polite_kwargs\n"
                          "subprocess.run(['git'], check=True, **hidden_popen_kwargs())\n"
                          "subprocess.Popen(['ue'], **ue_polite_kwargs())\n"
                          "DOC = 'never subprocess.run(x) or os.system(y) bare'  # subprocess.call(z)\n",
    "tools/launch_ok.ps1": "<#\n  Start-Process foo.exe\n#>\n# Start-Process bar.exe\n"
                           "$p = Start-Process -FilePath $exe `\n    -ArgumentList $a -PassThru -NoNewWindow\n"
                           "Start-Process pwsh -WindowStyle Hidden -ArgumentList '-File', 'x.ps1'\n",
    "tools/launch_ok.cmd": "@echo off\nstart /b \"\" tool.exe\n",
}

# rule label -> (file, content) that must make exactly that rule fire
VIOLATIONS = {
    "game-path": ("tools/bad.py", 'P = "/Game/Art/SM_Missing.SM_Missing"\n'),
    "machine-path": ("tools/bad.py", 'P = r"e:\\AshenSpire\\Saved"\n'),
    "socket-writer": ("tools/bad.py", "unreal.X.upsert_skeletal_mesh_socket(a)\n"),
    "catalog-ref": ("Config/Equipment/GearCatalog.json", '{"items": [{"f": "ArtSource/A/unlisted.fbx"}]}'),
    "python-syntax": ("tools/bad.py", 'P = "C\\d"\n'),  # invalid escape -> SyntaxWarning
    "test-list": ("Source/Game/Private/Tests/T2.cpp", 'IMPLEMENT_SIMPLE_AUTOMATION_TEST(FT2, "AshenWorld.New", F)\n'),
    "test-list-render": ("Source/Game/Private/Tests/T3.cpp", 'IMPLEMENT_SIMPLE_AUTOMATION_TEST(FT3, "AshenPIE.New", F)\n'),
    "test-list-prefix-overlap": ("tools/expected_render_tests.txt", "# filter: AshenCombat\nAshenCombat.A.B\n"),
    "doc-link": ("docs/bad.md", "Scope lives in `docs/GONE.md`.\n"),
    # the prefix allowlist must not leak to look-alike paths outside docs/devlog/
    "doc-link-prefix": ("docs/devlog_notes.md", "Scope lives in `docs/GONE.md`.\n"),
    "no-retrack": ("ArtSource/Exports/dump.fbx", "x"),
    "codebase-map-dead-path": ("docs/CODEBASE_MAP.md", "- `Thing.h`; runner `tools/gone_runner.ps1 -All`.\n"),
    "codebase-map-dead-game-path": ("docs/CODEBASE_MAP.md", "- `Thing.h`; mesh `/Game/Art/SM_Missing`.\n"),
    "codebase-map-unnamed-header": ("Source/Game/Public/ThingTwo.h", ""),
    "hidden-launch-py": ("tools/bad.py", "import subprocess\nsubprocess.run(['ffmpeg', '-y'], check=True)\n"),
    "hidden-launch-py-helper-wrong": ("tools/bad.py", "import subprocess\nsubprocess.Popen(['x'], **other_kwargs())\n"),
    "hidden-launch-os-system": ("tools/bad.py", "import os\nos.system('cmd /c dir')\n"),
    "hidden-launch-from-import": ("tools/bad.py", "from subprocess import run\nrun(['x'])\n"),
    "hidden-launch-ps1": ("tools/bad.ps1", "$p = Start-Process -FilePath $exe `\n    -ArgumentList $a -PassThru\n"),
    "hidden-launch-ps1-normal": ("tools/bad.ps1", "Start-Process cmd.exe -WindowStyle Normal\n"),
    "hidden-launch-bat": ("tools/bad.bat", "@echo off\nstart \"\" cmd /c build.bat\n"),
}


def run_in_fake_repo(extra: dict[str, str]) -> tuple[int, str]:
    with tempfile.TemporaryDirectory(prefix="check_repo_selftest_") as td:
        root = Path(td)
        for rel_path, text in {**CLEAN, **extra}.items():
            p = root / rel_path
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        shutil.copy(HERE / "check_repo.py", root / "tools" / "check_repo.py")
        shutil.copy(HERE / "ashen_paths.py", root / "tools" / "ashen_paths.py")  # check_repo imports it
        subprocess.run(["git", "init", "-q"], cwd=root, check=True, **hidden_popen_kwargs())
        subprocess.run(["git", "add", "-A"], cwd=root, check=True, **hidden_popen_kwargs())
        r = subprocess.run([sys.executable, str(root / "tools" / "check_repo.py")], cwd=root,
                           capture_output=True, text=True, **hidden_popen_kwargs())
        return r.returncode, r.stdout + r.stderr


def main() -> int:
    problems = []
    code, out = run_in_fake_repo({})
    if code != 0:
        problems.append(f"clean fake repo should pass, got exit {code}:\n{out}")
    for rule, (path, text) in VIOLATIONS.items():
        expected_rule = next((r for r in ("test-list", "codebase-map", "doc-link", "hidden-launch")
                              if rule.startswith(r)), rule)
        code, out = run_in_fake_repo({path: text})
        fired = {line.split("]")[0].strip(" [") for line in out.splitlines() if line.strip().startswith("[")}
        fired.discard("CHECK_REPO")
        if code == 0 or fired != {expected_rule}:
            problems.append(f"planted '{rule}': exit {code}, rules fired {sorted(fired)}:\n{out}")
        if rule == "test-list-prefix-overlap" and ("overlapping filter prefix" not in out or "listed in multiple manifests" not in out):
            problems.append(f"planted '{rule}' did not trigger overlap checks:\n{out}")
    if problems:
        print("[CHECK_REPO_SELFTEST] FAIL")
        for p in problems:
            print("  " + p.replace("\n", "\n  "))
        return 1
    print(f"[CHECK_REPO_SELFTEST] OK - clean repo passes, {len(VIOLATIONS)}/{len(VIOLATIONS)} planted violations caught "
          "by exactly their rule")
    return 0


if __name__ == "__main__":
    sys.exit(main())
