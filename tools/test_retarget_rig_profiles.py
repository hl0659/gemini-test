#!/usr/bin/env python3
"""Fail-closed unit tests for Config/Animation/RigProfiles/*.json and RetargetManifests/*.json."""
from __future__ import annotations

import copy
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ue5_retarget_rig as rr


def check(cond: bool, msg: str) -> None:
    """Explicit check that still fails under python -O (bare asserts are stripped)."""
    if not cond:
        raise SystemExit(f"TEST_RETARGET_RIG_PROFILES_FAIL: {msg}")


def main() -> None:
    profiles = {p.stem: rr.load_json(p) for p in sorted(rr.PROFILES_DIR.glob("*.json"))}
    check(len(profiles) >= 2, f"Expected >=2 rig profiles, got {len(profiles)}")

    checks = 0
    for pname, prof in profiles.items():
        errs = rr.validate_rig_profile(prof)
        check(not errs, f"Profile '{pname}' invalid: {errs}")
        checks += 1

    # Every manifest on disk must validate (none ship yet: the Ash Hound manifest is parked on a4/ash-hound).
    for mp in sorted(rr.MANIFESTS_DIR.glob("*.json")):
        m = rr.load_json(mp)
        errs = rr.validate_manifest(m, profiles)
        check(not errs, f"Manifest '{mp.name}' invalid: {errs}")
        checks += 1

    # Fixture manifest built from the real profiles, so validate_manifest is always exercised.
    m0 = {
        "manifest_name": "test_fixture_fab_wolf_to_ash_hound",
        "target_profile": "ash_hound",
        "out_package_dir": "/Game/Art/Animations/Monsters",  # never written: validation only
        "report_path": "Saved/QA/Retarget/test_fixture_report.json",
        "clips": [
            {"source_profile": "fab_wolf", "source_clip_rel": "Animations/ANIM_Wolf_Walk", "out_name": "A_Fixture_Walk"},
            {
                "source_profile": "fab_fox",
                "source_clip_rel": "Animations/ANIM_Fox_Attack",
                "out_name": "A_Fixture_Bite",
                "montage": {"name": "AM_Fixture_Bite", "is_attack": True},
            },
        ],
    }
    errs = rr.validate_manifest(m0, profiles)
    check(not errs, f"Fixture manifest invalid: {errs}")
    checks += 1

    # Planted-defect fail-closed checks
    bad_prof = copy.deepcopy(profiles["ash_hound"])
    bad_prof["chains"].append(bad_prof["chains"][0])
    check(rr.validate_rig_profile(bad_prof), "Planted duplicate chain must fail")
    checks += 1

    bad_topo = copy.deepcopy(profiles)
    bad_topo["fab_wolf"] = copy.deepcopy(profiles["fab_wolf"])
    bad_topo["fab_wolf"]["topology"] = "biped"
    check(rr.validate_manifest(m0, bad_topo), "Planted topology mismatch must fail")
    checks += 1

    bad_dup = copy.deepcopy(m0)
    bad_dup["clips"].append(bad_dup["clips"][0])
    check(rr.validate_manifest(bad_dup, profiles), "Planted duplicate out_name must fail")
    checks += 1

    bad_src = copy.deepcopy(m0)
    bad_src["clips"][0]["source_profile"] = "no_such_profile"
    check(rr.validate_manifest(bad_src, profiles), "Planted unknown source_profile must fail")
    checks += 1

    print(f"TEST_RETARGET_RIG_PROFILES_OK ({checks}/{checks} checks)")


if __name__ == "__main__":
    main()
