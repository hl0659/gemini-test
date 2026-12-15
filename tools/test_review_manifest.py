#!/usr/bin/env python3
"""Self-test for tools/review_manifest.py (CI: repo-checks). The shipped sample manifest must pass, and every planted
defect must be caught with its own message. Run: python tools/test_review_manifest.py  (exit 1 on any failure)."""
from __future__ import annotations

import copy
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import review_manifest as rm  # noqa: E402

failures: list[str] = []
checks = 0


def expect(cond: bool, what: str) -> None:
    global checks
    checks += 1
    if not cond:
        failures.append(what)


hub, allowed = rm.read_review_config()
presets = rm.lookdev_preset_ids()
sample = json.loads(rm.MANIFEST.read_text(encoding="utf-8"))
expect(hub == "/Game/Maps/L_ReviewHub", f"HubMap from DefaultGame.ini, got '{hub}'")
expect("StartLiveGoblinPack" in allowed and len(allowed) >= 1, f"AllowedSpawners from DefaultGame.ini, got {allowed}")
expect(len(presets) >= 2, f"lookdev preset ids from Config/LookDev, got {presets}")

base_errs = rm.validate(sample, hub_map=hub, allowed=allowed, presets=presets)
expect(base_errs == [], f"shipped sample manifest must pass, got {base_errs}")
expect(rm.main(["x"]) == 0, "CLI must exit 0 on the shipped sample")
expect(len(rm.station_maps(sample)) >= 3, "sample must cover today's 3 maps")


def planted(name: str, mutate, needle: str, *, hub_map: str | None = None, allow: list[str] | None = None) -> None:
    data = copy.deepcopy(sample)
    mutate(data)
    errs = rm.validate(data, hub_map=hub if hub_map is None else hub_map,
                       allowed=allowed if allow is None else allow, presets=presets)
    expect(any(needle in e for e in errs), f"planted '{name}' not caught (wanted '{needle}', got {errs})")


def s0(d):
    return d["stations"][0]


planted("unknown top key", lambda d: d.update(extra=1), "unknown key 'extra'")
planted("unknown station key", lambda d: s0(d).update(camera="x"), "unknown key 'camera'")
planted("unknown viewpoint key", lambda d: d["stations"][2]["viewpoint"].update(fov=70), "unknown key 'fov'")
planted("unknown spawner key", lambda d: s0(d)["spawner"].update(delay=2), "unknown key 'delay'")
planted("schema version", lambda d: d.update(schema_version=2), "'schema_version' must be 1")
planted("map has no .umap", lambda d: s0(d).update(map="/Game/Maps/" + "L_DoesNotExist"), "has no .umap")
planted("map not a /Game path", lambda d: s0(d).update(map="L_CombatTestRoom"), "must be a /Game/ package path")
planted("map is the hub", lambda d: s0(d).update(map=hub), "hub map itself")
planted("spawner off allow-list", lambda d: s0(d)["spawner"].update(function="DestroyEverything"), "not on the allow-list")
planted("allow-list without the name", lambda d: None, "not on the allow-list", allow=["StartLive1v1Duel"])
planted("spawner args not ints", lambda d: s0(d)["spawner"].update(args=[8, "x"]), "list of integers")
planted("zero stations", lambda d: d.update(stations=[]), "0 stations")
planted("ten stations", lambda d: d.update(stations=[dict(s0(d), id=f"s{i}") for i in range(10)]), "10 stations")
planted("duplicate id", lambda d: d["stations"][1].update(id=s0(d)["id"]), "duplicate id")
planted("bad id", lambda d: s0(d).update(id="Goblin Pack"), "'id' may hold only")
planted("missing title", lambda d: s0(d).pop("title"), "'title' must be a non-empty string")
planted("empty judge_only", lambda d: s0(d).update(judge_only=[]), "needs at least one line")
planted("missing known_broken", lambda d: s0(d).pop("known_broken"), "'known_broken' must be a list")
planted("unknown preset", lambda d: d["stations"][2].update(lookdev_preset="Mood_Z"), "lookdev_preset 'Mood_Z'")
planted("viewpoint both kinds", lambda d: d["stations"][2]["viewpoint"].update(location=[0, 0, 0]), "either 'lookdev' or")
planted("viewpoint short vector", lambda d: d["stations"][2].update(viewpoint={"location": [0, 0], "rotation": [0, 0, 0]}),
        "lists of 3 numbers")
planted("hub map missing", lambda d: None, "HubMap", hub_map="/Game/Maps/" + "L_NoHub")
# Behaviour probe expectations (same fixtures as AshenWorld.ReviewHub.SampleManifestStationsAndAllowList).
expect(sum(1 for st in sample["stations"] if "probe" in st) >= 2, "sample must probe the two creature stations")
planted("probe not an object", lambda d: s0(d).update(probe=5), "'probe' must be an object")
planted("unknown probe key", lambda d: s0(d)["probe"].update(min_fps=30), "unknown key 'min_fps'")
planted("probe key missing", lambda d: s0(d)["probe"].pop("min_moved_cm"), "'min_moved_cm' must be a number from 0 to 5000")
planted("probe duration too short", lambda d: s0(d)["probe"].update(duration_s=1), "'duration_s' must be a number from 3 to 60")
planted("probe creatures not int", lambda d: s0(d)["probe"].update(min_creatures=2.5), "'min_creatures' must be an integer from 1 to 32")
planted("probe pitch out of range", lambda d: s0(d)["probe"].update(max_pitch_deg=120), "'max_pitch_deg' must be a number from 1 to 90")
planted("probe crowded not int", lambda d: s0(d)["probe"].update(max_crowded=1.5), "'max_crowded' must be an integer from 0 to 32")
planted("probe facing key missing", lambda d: s0(d)["probe"].pop("min_facing_median_deg"), "'min_facing_median_deg' must be a number from 0 to 90")
planted("probe sound bool", lambda d: s0(d)["probe"].update(min_sound_events=True), "'min_sound_events' must be an integer")

if failures:
    print(f"[REVIEW_MANIFEST_TEST] FAIL - {len(failures)} of {checks} checks:")
    for f in failures:
        print(f"  - {f}")
    sys.exit(1)
print(f"[REVIEW_MANIFEST_TEST] OK - {checks} checks (sample passes, every planted defect caught)")
