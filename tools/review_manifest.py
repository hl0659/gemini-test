#!/usr/bin/env python3
"""Validate the review hub manifest (Config/Review/review_manifest.json). Pure Python, no Unreal.

    python tools/review_manifest.py [path/to/review_manifest.json]

Exits 1 and lists every problem if the manifest is invalid. Same rules as the runtime parser
(Source/AshenWorld/Private/AshenReviewManifest.cpp) plus repo checks the game cannot do cheaply:
  - unknown keys anywhere, wrong types, missing required fields, 1-9 stations, unique ids;
  - every station map is a /Game path with a .umap under Content/, and is not the hub map;
  - the hub map (HubMap in Config/DefaultGame.ini) exists;
  - lookdev_preset ids exist in Config/LookDev/Floor1_ArtDirection_Presets.json;
  - spawner function names are in AllowedSpawners ([/Script/AshenWorld.AshenReviewSubsystem] in DefaultGame.ini).
Not checked here (the logic test AshenWorld.ReviewHub.SampleManifestStationsAndAllowList does it in Unreal):
spawner arg counts against the UFUNCTION, lookdev viewpoint names, which maps hold an AAshenLookDevRig.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "Config" / "Review" / "review_manifest.json"
GAME_INI = ROOT / "Config" / "DefaultGame.ini"
LOOKDEV_JSON = ROOT / "Config" / "LookDev" / "Floor1_ArtDirection_Presets.json"
SECTION = "[/Script/AshenWorld.AshenReviewSubsystem]"

TOP_KEYS = {"schema_version", "build", "stations"}
STATION_KEYS = {"id", "title", "map", "lookdev_preset", "viewpoint", "spawner", "probe", "judge_only", "known_broken", "notes"}
VIEWPOINT_KEYS = {"lookdev", "location", "rotation"}
SPAWNER_KEYS = {"function", "args"}
# Behaviour probe expectations (all required): key -> (min, max, integer). Same ranges as AshenReviewManifest.cpp.
PROBE_KEYS = {
    "duration_s": (3, 60, False),
    "min_creatures": (0, 32, True),  # 0: a no-enemy station (player movement) still records its probe
    "min_moved_cm": (0, 5000, False),
    "engage_cm": (50, 3000, False),
    "min_attacks": (0, 1000, True),
    "floor_tolerance_cm": (1, 200, False),
    "max_pitch_deg": (1, 90, False),
    "min_head_height_cm": (0, 500, False),
    "min_sound_events": (0, 10000, True),
    "creature_radius_cm": (0, 10000, False),
    "max_body_pitch_deg": (1, 180, False),
    "min_spacing_median_cm": (0, 1000, False),
    "crowd_radius_cm": (0, 500, False),
    "max_crowded": (0, 32, True),
    "max_idle_s": (0.5, 60, False),
    "min_facing_median_deg": (0, 90, False),
    "spawn_max_slope_deg": (0, 90, False),
    "spawn_min_enemy_cm": (0, 10000, False),
}
ID_RE = re.compile(r"^[a-z0-9_\-]+$")
MAX_STATIONS = 9


def read_review_config(ini_path: Path = GAME_INI) -> tuple[str, list[str]]:
    """(HubMap, AllowedSpawners) from the review subsystem section of DefaultGame.ini."""
    hub, allowed, inside = "", [], False
    for raw in ini_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if line.startswith("["):
            inside = line == SECTION
            continue
        if not inside or not line or line.startswith(";"):
            continue
        key, _, value = line.partition("=")
        if key == "HubMap":
            hub = value.strip()
        elif key == "+AllowedSpawners":
            allowed.append(value.strip())
    return hub, allowed


def lookdev_preset_ids(path: Path = LOOKDEV_JSON) -> set[str]:
    data = json.loads(path.read_text(encoding="utf-8"))
    return {p.get("preset_id", "") for p in data.get("presets", []) if isinstance(p, dict)}


def map_exists(game_path: str, root: Path = ROOT) -> bool:
    return (root / "Content" / (game_path[len("/Game/"):] + ".umap")).is_file()


def _nonempty_str(v) -> bool:
    return isinstance(v, str) and v.strip() != ""


def _num_list(v, n: int) -> bool:
    return isinstance(v, list) and len(v) == n and all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in v)


def _probe_errors(pr, where: str) -> list[str]:
    if not isinstance(pr, dict):
        return [f"{where.rsplit(' ', 1)[0]}: 'probe' must be an object"]
    errs = [f"{where}: unknown key '{k}'" for k in pr if k not in PROBE_KEYS]
    for key, (lo, hi, want_int) in PROBE_KEYS.items():
        v = pr.get(key)
        ok = isinstance(v, (int, float)) and not isinstance(v, bool) and lo <= v <= hi and (not want_int or float(v).is_integer())
        if not ok:
            errs.append(f"{where}: '{key}' must be {'an integer' if want_int else 'a number'} from {lo:g} to {hi:g}")
    return errs


def validate(data, *, hub_map: str, allowed: list[str], presets: set[str], root: Path = ROOT) -> list[str]:
    errs: list[str] = []
    if not isinstance(data, dict):
        return ["manifest: not a JSON object"]
    errs += [f"manifest: unknown key '{k}'" for k in data if k not in TOP_KEYS]
    if data.get("schema_version") != 1 or isinstance(data.get("schema_version"), bool):
        errs.append("manifest: 'schema_version' must be 1")
    if "build" in data and not _nonempty_str(data["build"]):
        errs.append("manifest: 'build' must be a non-empty string")
    if not hub_map or not hub_map.startswith("/Game/") or not map_exists(hub_map, root):
        errs.append(f"config: HubMap '{hub_map}' has no .umap under Content/")
    stations = data.get("stations")
    if not isinstance(stations, list):
        return errs + ["manifest: 'stations' must be a list"]
    if not 1 <= len(stations) <= MAX_STATIONS:
        errs.append(f"manifest: {len(stations)} stations; keys 1-9 allow 1 to {MAX_STATIONS}")
    seen: set[str] = set()
    for i, st in enumerate(stations, 1):
        where = f"station {i}"
        if not isinstance(st, dict):
            errs.append(f"{where}: must be an object")
            continue
        errs += [f"{where}: unknown key '{k}'" for k in st if k not in STATION_KEYS]
        for key in ("id", "title", "map"):
            if not _nonempty_str(st.get(key)):
                errs.append(f"{where}: '{key}' must be a non-empty string")
        sid = st.get("id")
        if _nonempty_str(sid):
            if not ID_RE.match(sid):
                errs.append(f"{where}: 'id' may hold only a-z, 0-9, _ and -")
            if sid in seen:
                errs.append(f"{where}: duplicate id '{sid}'")
            seen.add(sid)
        m = st.get("map")
        if _nonempty_str(m):
            if not m.startswith("/Game/"):
                errs.append(f"{where}: 'map' must be a /Game/ package path, got '{m}'")
            elif not map_exists(m, root):
                errs.append(f"{where}: map {m} has no .umap under Content/")
            elif m == hub_map:
                errs.append(f"{where}: map is the hub map itself")
        for key, need_one in (("judge_only", True), ("known_broken", False)):
            lines = st.get(key)
            if not isinstance(lines, list) or not all(_nonempty_str(x) for x in lines):
                errs.append(f"{where}: '{key}' must be a list of non-empty strings")
            elif need_one and not lines:
                errs.append(f"{where}: '{key}' needs at least one line")
        for key in ("lookdev_preset", "notes"):
            if key in st and not _nonempty_str(st[key]):
                errs.append(f"{where}: '{key}' must be a non-empty string")
        if _nonempty_str(st.get("lookdev_preset")) and st["lookdev_preset"] not in presets:
            errs.append(f"{where}: lookdev_preset '{st['lookdev_preset']}' is not in {LOOKDEV_JSON.name}")
        if "viewpoint" in st:
            vp = st["viewpoint"]
            if not isinstance(vp, dict):
                errs.append(f"{where}: 'viewpoint' must be an object")
            else:
                errs += [f"{where} viewpoint: unknown key '{k}'" for k in vp if k not in VIEWPOINT_KEYS]
                has_ld, has_tf = "lookdev" in vp, ("location" in vp or "rotation" in vp)
                if has_ld == has_tf:
                    errs.append(f"{where} viewpoint: give either 'lookdev' or 'location'+'rotation'")
                elif has_ld and not _nonempty_str(vp["lookdev"]):
                    errs.append(f"{where} viewpoint: 'lookdev' must be a non-empty string")
                elif has_tf and not (_num_list(vp.get("location"), 3) and _num_list(vp.get("rotation"), 3)):
                    errs.append(f"{where} viewpoint: 'location' and 'rotation' must be lists of 3 numbers")
        if "spawner" in st:
            sp = st["spawner"]
            if not isinstance(sp, dict):
                errs.append(f"{where}: 'spawner' must be an object")
            else:
                errs += [f"{where} spawner: unknown key '{k}'" for k in sp if k not in SPAWNER_KEYS]
                fn = sp.get("function")
                if not _nonempty_str(fn):
                    errs.append(f"{where} spawner: 'function' must be a non-empty string")
                elif fn not in allowed:
                    errs.append(f"{where} spawner: '{fn}' is not on the allow-list (AllowedSpawners in DefaultGame.ini)")
                args = sp.get("args", [])
                if not isinstance(args, list) or not all(isinstance(a, int) and not isinstance(a, bool) for a in args):
                    errs.append(f"{where} spawner: 'args' must be a list of integers")
        if "probe" in st:
            errs += _probe_errors(st["probe"], f"{where} probe")
    return errs


def station_maps(data) -> list[str]:
    """Unique station map paths in manifest order (tools/package_review_build.ps1 reads the same field)."""
    out: list[str] = []
    for st in data.get("stations", []):
        if isinstance(st, dict) and isinstance(st.get("map"), str) and st["map"] not in out:
            out.append(st["map"])
    return out


def main(argv: list[str]) -> int:
    path = Path(argv[1]) if len(argv) > 1 else MANIFEST
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"[REVIEW_MANIFEST] FAIL - cannot read {path}: {exc}")
        return 1
    hub, allowed = read_review_config()
    errs = validate(data, hub_map=hub, allowed=allowed, presets=lookdev_preset_ids())
    if errs:
        print(f"[REVIEW_MANIFEST] FAIL - {len(errs)} problem(s) in {path.name}:")
        for e in errs:
            print(f"  - {e}")
        return 1
    print(f"[REVIEW_MANIFEST] OK - {len(data['stations'])} station(s), maps: {', '.join(station_maps(data))}; hub {hub}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
