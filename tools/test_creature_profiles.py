#!/usr/bin/env python3
"""Fail-closed check of every Config/Creatures/<id>.json plus planted-defect self-test (pure Python, no UE).

1. Every real profile must pass tools/lib/creature_profile.py validate() (schema, refs, ASSET_SOURCES listing,
   /Game inputs, local refs, socket applier, no values copied from Config/Gore). 0 profiles is a failure.
2. Each planted defect (a mutated copy of a real profile) must be rejected with the expected rule tag.
3. Step parsing: unknown, duplicate and reserved ("retarget") steps must raise; import,gore must parse.
Exit 0 only if all of that holds. Run: python tools/test_creature_profiles.py
"""
from __future__ import annotations

import copy
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "lib"))
import creature_profile as cp  # noqa: E402

ROOT = cp.ROOT
problems: list[str] = []
assertions = 0


def expect(cond: bool, msg: str) -> None:
    global assertions
    assertions += 1
    if not cond:
        problems.append(msg)


def tracked_files() -> set[str]:
    try:
        return set(subprocess.check_output(["git", "ls-files"], cwd=ROOT, text=True).splitlines())
    except (OSError, subprocess.CalledProcessError):
        return set()


def _set(d, path, value):
    *head, last = path
    for k in head:
        d = d[k]
    if value is _DELETE:
        del d[last]
    else:
        d[last] = value


_DELETE = object()

# (name, list of (key path, new value), rule tag that must appear)
DEFECTS = [
    ("unknown top-level key", [(("colour",), "red")], "schema"),
    ("unknown nested key", [(("import", "mesh", "lod_bias"), 1)], "schema"),
    ("missing required key", [(("import", "mesh", "fbx"), _DELETE)], "schema"),
    ("wrong type", [(("import", "mesh", "height_cm_range"), [165.0, 135.0])], "schema"),
    ("bad texture mode", [(("import", "textures", 0, "files", "T_Ashen_Goblin_Floor1_D.png"), "SRGB")], "schema"),
    ("absolute source path", [(("import", "mesh", "fbx"), "E" + ":/AshenSpire/ArtSource/x.fbx")], "schema"),
    ("unknown cut basis", [(("gore", "cut_basis"), "guess")], "schema"),
    ("id != file stem", [(("id",), "Troll")], "id"),
    ("gore config missing", [(("gore_config",), "Config/Gore/Nope.json")], "ref"),
    ("rig profile missing", [(("rig_profile",), "Config/Animation/RigProfiles/nope.json")], "ref"),
    ("montage timings missing", [(("montage_timings",), "Config/Animation/Nope_MontageTimings.json")], "ref"),
    ("unlisted source fbx", [(("import", "mesh", "fbx"), "ArtSource/Exports/Goblin/SKM_Unlisted.fbx")], "source"),
    ("source outside ArtSource", [(("import", "weapons", 0, "fbx"), "Content/x.fbx")], "source"),
    ("missing parent material", [(("import", "materials", 0, "parent"), "/Game/Art/Materials/" + "M_DoesNotExist")], "game-path"),
    ("missing weapon material", [(("import", "weapons", 0, "default_material"), "/Game/Art/Materials/" + "MI_Nope")], "game-path"),
    ("texture not imported", [(("import", "materials", 0, "textures", "AlbedoMap"), "T_Nope_D")], "local-ref"),
    ("skin material undefined", [(("import", "skin_material"), "MI_Nope")], "local-ref"),
    ("weapon material undefined", [(("import", "weapons", 2, "default_material"), "M_Nope")], "local-ref"),
    ("pbr material given a parent", [(("import", "materials", 2, "parent"), "/Game/Art/Materials/M_AshenCharacter")], "schema"),
    ("socket applier missing", [(("import", "socket", "apply"), "apply_nope_contract")], "socket"),
    ("copied gore section", [(("gore", "trigger_rules"), {"max_world_gibs": 20})], "schema"),
    ("copied gore key in a free map", [(("import", "materials", 0, "scalars", "bleed_dps"), 6.0)], "gore-dup"),
    ("copied gore string", [(("import", "require_assets"),
                             ["/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1"])], "gore-dup"),
    ("copied gore object path", [(("import", "hand_pose", "dest"), "/Game/Art/Characters/Monsters/Goblin_Floor1/Gore")], None),
]


def main() -> int:
    tracked = tracked_files()
    expect(bool(tracked), "git ls-files returned nothing (run inside the repo)")
    paths = sorted((ROOT / cp.PROFILE_DIR).glob("*.json"))
    expect(len(paths) > 0, f"no profiles found in {cp.PROFILE_DIR}")
    real = {}
    for p in paths:
        try:
            prof = json.loads(p.read_text(encoding="utf-8"))
        except ValueError as e:
            expect(False, f"{p.name}: invalid JSON: {e}")
            continue
        errs = cp.validate(prof, p.name, ROOT, tracked)
        expect(not errs, f"{p.name} invalid:\n    " + "\n    ".join(errs))
        real[p.name] = prof

    base_name = "Goblin.json"
    expect(base_name in real, f"planted defects need {cp.PROFILE_DIR}/{base_name}")
    if base_name in real:
        for name, edits, rule in DEFECTS:
            prof = copy.deepcopy(real[base_name])
            for path, value in edits:
                _set(prof, path, value)
            errs = cp.validate(prof, base_name, ROOT, tracked)
            if rule is None:  # control: a legal value that merely shares a prefix with a gore path must pass
                expect(not errs, f"control '{name}' wrongly rejected: {errs}")
            else:
                expect(any(e.startswith(rule + ":") for e in errs), f"defect '{name}' not caught as {rule}: {errs or 'no errors'}")

        # Local-source preflight: an empty root has none of the generated sources, so every one is reported.
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            miss = cp.missing_local_sources(real[base_name], cp.STEPS, Path(tmp))
            expect(real[base_name]["import"]["mesh"]["fbx"] in miss and real[base_name]["gore"]["manifest"] in miss,
                   f"missing_local_sources() did not report missing sources: {miss}")

    for text, ok in [("import,gore", True), ("gore,import", True), ("import", True), ("retarget", False),
                     ("import,retarget", False), ("import,import", False), ("imprt", False), ("", False)]:
        try:
            steps = cp.parse_steps(text)
            expect(ok, f"parse_steps({text!r}) should fail, got {steps}")
            if text == "gore,import":
                expect(steps == ["import", "gore"], f"steps not in canonical order: {steps}")
        except ValueError as e:
            expect(not ok, f"parse_steps({text!r}) should pass, raised {e}")
            if text == "retarget":
                expect("not yet" in str(e), f"retarget error must say 'not yet': {e}")
    try:
        cp.load("NoSuchCreature", ROOT, tracked)
        expect(False, "load() of a missing profile did not raise")
    except cp.ProfileError:
        expect(True, "")

    if problems:
        print(f"FAIL - {len(problems)} problem(s):")
        for p in problems:
            print("  - " + p)
        return 1
    print(f"OK - {len(real)} profile(s) valid, {len([d for d in DEFECTS if d[2]])} planted defects rejected, "
          f"{assertions} assertions")
    return 0


if __name__ == "__main__":
    sys.exit(main())
