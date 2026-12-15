#!/usr/bin/env python3
"""Self-test for tools/diff_asset_dump.py: identical dumps pass, every planted difference fails (honesty rule 4).

Builds a small dump shaped like real ue5_dump_assets.py output (goblin mesh, MI, gore profile), plants one
difference per scenario, runs the real CLI as a subprocess and asserts the exit code (0 same / 1 diff / 2 bad
input) and that the output names the offending asset and field.  Run: python tools/test_diff_asset_dump.py
"""
from __future__ import annotations

import copy
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE / "diff_asset_dump.py"
G = "/Game/Art/Characters/Monsters/Goblin_Floor1"
SKM, MI, GORE = f"{G}/SKM_Monster_Goblin_Floor1", f"{G}/MI_Ashen_Goblin_Floor1", "/Game/Data/AI/DA_Gore_Goblin_Floor1"

BASE = {
    "format": "ashen-asset-dump/1",
    "rounding": {"cm": 2, "deg": 3, "quat": 5, "scalar": 4},
    "folders": [G, "/Game/Data/AI"],
    "assets": {
        SKM: {"class": "/Script/Engine.SkeletalMesh", "bone_count": 3, "bones": ["root", "pelvis", "hand_r"],
              "bounds": {"box_extent": [52.21, 16.52, 75.0], "origin": [-0.05, 0.4, 74.97], "sphere_radius": 92.86},
              "lod_count": 1, "triangles_per_lod": [22000], "vertices_per_lod": [21999],
              "material_slots": [{"slot": "MI_Ashen_Goblin_Floor1", "material": f"{MI}.MI_Ashen_Goblin_Floor1"}],
              "sockets": {"weapon_r_socket": {"bone": "hand_r", "location": [0.17, -13.05, 1.78],
                                              "rotation_rpy": [90.865, -0.693, -129.451], "scale": [1.0, 1.0, 1.0]}}},
        MI: {"class": "/Script/Engine.MaterialInstanceConstant", "parent": "/Game/Art/Materials/M_AshenCharacter",
             "scalar_params": {"AlbedoGain": 1.0, "CreviceDarken": 0.2}, "vector_params": {"AlbedoTint": [1.0, 1.0, 1.0, 1.0]},
             "texture_params": {"AlbedoMap": f"{G}/T_Ashen_Goblin_Floor1_D"}, "static_switches": {}},
        GORE: {"class": "/Script/AshenCombat.AshenGoreProfile", "properties": {
            "max_world_gibs": 20, "zones": [
                {"zone_id": "Head", "hide_bone": "head", "bleed_dps": 0.0, "sever_impulse": 320.0, "gameplay_effect": "INSTANT_KILL"},
                {"zone_id": "UpperArmR", "hide_bone": "upperarm_r", "bleed_dps": 6.0, "sever_impulse": 280.0, "gameplay_effect": "BLEED_STAGGER"}]}},
    },
}


def _mi(d): d["assets"][MI]["scalar_params"]["CreviceDarken"] = 0.25
def _sock_missing(d): d["assets"][SKM]["sockets"].pop("weapon_r_socket")
def _sock_moved(d): d["assets"][SKM]["sockets"]["weapon_r_socket"]["location"][1] = -12.05
def _sock_rebound(d): d["assets"][SKM]["sockets"]["weapon_r_socket"]["bone"] = "lowerarm_r"
def _gore(d): d["assets"][GORE]["properties"]["zones"][1]["bleed_dps"] = 7.5
def _gore_zone_gone(d): d["assets"][GORE]["properties"]["zones"].pop()
def _extra(d): d["assets"][f"{G}/Gore/SM_Goblin_Stump_Tail"] = {"class": "/Script/Engine.StaticMesh", "lod_count": 1}
def _missing(d): d["assets"].pop(MI)
def _bounds_small(d): d["assets"][SKM]["bounds"]["box_extent"][0] = 52.22
def _type_change(d): d["assets"][GORE]["properties"]["max_world_gibs"] = "20"
def _null(d): d["assets"][SKM]["material_slots"][0]["material"] = None
def _rounding(d): d["rounding"]["cm"] = 1

# (name, mutation, tolerance file or None, expected exit, text that must appear in the output)
CASES = [
    ("identical", None, None, 0, "ASSET_DIFF_SAME 3 assets"),
    ("changed MI param", _mi, None, 1, f"{MI}  scalar_params.CreviceDarken: 0.2 -> 0.25"),
    ("missing socket", _sock_missing, None, 1, f"{SKM}  sockets.weapon_r_socket.bone: \"hand_r\" -> <missing>"),
    ("moved socket", _sock_moved, None, 1, f"{SKM}  sockets.weapon_r_socket.location[1]: -13.05 -> -12.05"),
    ("socket re-parented", _sock_rebound, None, 1, "sockets.weapon_r_socket.bone"),
    ("gore zone value", _gore, None, 1, f"{GORE}  properties.zones[1].bleed_dps: 6.0 -> 7.5"),
    ("gore zone removed", _gore_zone_gone, None, 1, "properties.zones.length: 2 -> 1"),
    ("extra asset", _extra, None, 1, "SM_Goblin_Stump_Tail  EXTRA in new dump"),
    ("missing asset", _missing, None, 1, f"{MI}  MISSING in new dump"),
    ("int vs string", _type_change, None, 1, "properties.max_world_gibs: 20 -> \"20\""),
    ("material slot cleared", _null, None, 1, "material_slots[0].material"),
    ("rounding header changed", _rounding, None, 1, "<dump>  rounding"),
    ("bounds drift, exact default", _bounds_small, None, 1, "bounds.box_extent[0]: 52.21 -> 52.22"),
    ("bounds drift within tolerance", _bounds_small, {"fields": {"*:bounds.*": 0.02}}, 0, "ASSET_DIFF_SAME"),
    ("tolerance on other field only", _bounds_small, {"fields": {"*:sockets.*": 1.0}}, 1, "bounds.box_extent[0]"),
    ("tolerance never hides a non-number", _sock_rebound, {"fields": {"*": 1000.0}}, 1, "sockets.weapon_r_socket.bone"),
]


def _run(tmp, old, new, tol=None):
    a, b = tmp / "old.json", tmp / "new.json"
    a.write_text(json.dumps(old), encoding="utf-8")
    b.write_text(json.dumps(new), encoding="utf-8")
    cmd = [sys.executable, str(TOOL), str(a), str(b)]
    if tol is not None:
        t = tmp / "tol.json"
        t.write_text(json.dumps(tol) if isinstance(tol, dict) else tol, encoding="utf-8")
        cmd += ["--tolerance", str(t)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, p.stdout + p.stderr


def main():
    problems, ran = [], 0
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        for name, mut, tol, want_rc, want_text in CASES:
            new = copy.deepcopy(BASE)
            if mut:
                mut(new)
            rc, out = _run(tmp, BASE, new, tol)
            ran += 2
            if rc != want_rc:
                problems.append(f"{name}: exit {rc}, expected {want_rc}\n{out}")
            if want_text not in out:
                problems.append(f"{name}: output lacks {want_text!r}\n{out}")
            if want_rc == 1:
                ran += 1
                if "ASSET_DIFF_FAIL" not in out:
                    problems.append(f"{name}: no ASSET_DIFF_FAIL summary\n{out}")
        # Bad input must be exit 2, never a pass.
        for name, old, new, tol in [
            ("not a dump", {"hello": 1}, BASE, None),
            ("wrong format tag", dict(BASE, format="other/9"), BASE, None),
            ("negative tolerance", BASE, BASE, {"fields": {"*": -1}}),
            ("tolerance not json", BASE, BASE, "{nope"),
        ]:
            rc, out = _run(tmp, old, new, tol)
            ran += 1
            if rc != 2:
                problems.append(f"{name}: exit {rc}, expected 2\n{out}")
    if ran < 45:  # a self-test that stopped asserting proves nothing
        problems.append(f"only {ran} assertions ran - expected >= 45")
    if problems:
        print(f"[DIFF_ASSET_DUMP_SELFTEST] FAIL - {len(problems)} problem(s)")
        for p in problems:
            print("  " + p.replace("\n", "\n  "))
        return 1
    print(f"[DIFF_ASSET_DUMP_SELFTEST] OK - {ran} assertions: identical dumps exit 0, "
          f"{sum(1 for c in CASES if c[3] == 1)} planted differences exit 1, bad input exits 2")
    return 0


if __name__ == "__main__":
    sys.exit(main())
