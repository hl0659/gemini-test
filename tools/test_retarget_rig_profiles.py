#!/usr/bin/env python3
"""Fail-closed unit tests for Config/Animation/RigProfiles/*.json and RetargetManifests/*.json."""
from __future__ import annotations

import copy
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ue5_retarget_rig as rr


def main() -> None:
    profiles = {p.stem: rr.load_json(p) for p in sorted(rr.PROFILES_DIR.glob("*.json"))}
    assert len(profiles) >= 2, f"Expected >=2 rig profiles, got {len(profiles)}"

    checks = 0
    for pname, prof in profiles.items():
        errs = rr.validate_rig_profile(prof)
        assert not errs, f"Profile '{pname}' invalid: {errs}"
        checks += 1

    manifests = sorted(rr.MANIFESTS_DIR.glob("*.json"))
    assert len(manifests) >= 1, "Expected >=1 retarget manifest"
    for mp in manifests:
        m = rr.load_json(mp)
        errs = rr.validate_manifest(m, profiles)
        assert not errs, f"Manifest '{mp.name}' invalid: {errs}"
        checks += 1

    # Planted-defect fail-closed checks
    bad_prof = copy.deepcopy(profiles["ash_hound"])
    bad_prof["chains"].append(bad_prof["chains"][0])
    assert rr.validate_rig_profile(bad_prof), "Planted duplicate chain must fail"
    checks += 1

    bad_topo = copy.deepcopy(profiles)
    bad_topo["fab_wolf"] = copy.deepcopy(profiles["fab_wolf"])
    bad_topo["fab_wolf"]["topology"] = "biped"
    m0 = rr.load_json(manifests[0])
    assert rr.validate_manifest(m0, bad_topo), "Planted topology mismatch must fail"
    checks += 1

    bad_dup = copy.deepcopy(m0)
    bad_dup["clips"].append(bad_dup["clips"][0])
    assert rr.validate_manifest(bad_dup, profiles), "Planted duplicate out_name must fail"
    checks += 1

    print(f"TEST_RETARGET_RIG_PROFILES_OK ({checks}/{checks} checks)")


if __name__ == "__main__":
    main()
