"""Creature onboarding profile (Config/Creatures/<id>.json): schema, loader and fail-closed validator.

Pure Python (no `unreal`): used by tools/ue5_onboard_creature.py before it touches Content, and by
tools/test_creature_profiles.py in CI. A profile holds only what is unique to one creature. Values that
already live in another single source are referenced, never copied:
  gore_config      Config/Gore/<id>.json   (SKM + skeleton paths, zones, trigger rules, stump/gib asset paths)
  rig_profile      Config/Animation/RigProfiles/<x>.json      (optional, phase 2)
  montage_timings  Config/Animation/<x>_MontageTimings.json   (optional, phase 2)
  socket.apply     a function in tools/ue5_apply_socket_contract.py (socket_contract.json is the socket source)

Rules (each failure is one line "<rule>: <where>: <message>"):
  schema     unknown key, missing required key, wrong type or enum value
  id         "id" must equal the file stem
  ref        a referenced repo file must exist (gore_config, rig_profile, montage_timings)
  source     every ArtSource/ input must be in git or listed in docs/ASSET_SOURCES.md (AGENTS rule 9)
  game-path  /Game inputs (material parents, existing materials) must exist under Content/
  local-ref  texture/material names used by materials, skin_material and weapons must be defined in this profile
  socket     socket.apply must name a function defined in tools/ue5_apply_socket_contract.py
  gore-dup   a key, or a string value, that already lives in the referenced Config/Gore file
"""
from __future__ import annotations

import fnmatch
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROFILE_DIR = "Config/Creatures"
STEPS = ("import", "gore")
RESERVED_STEPS = {"retarget": "retarget is phase 2 of C3 and not implemented yet; run --steps import,gore"}

TEXTURE_MODES = ("D", "N", "ARM")
CUT_BASES = ("blender_fbx_mirror_y", "ue_normal_ref_up")


class ProfileError(Exception):
    def __init__(self, problems: list[str]):
        super().__init__("\n".join(problems))
        self.problems = problems


# ---- schema: dict of key -> (required, spec). spec is a type, a tuple of enum strings, a nested dict,
# ---- ("list", spec), ("map", spec) for free-form string keys, or a callable(value) -> error | None.
def _num(v):
    return None if isinstance(v, (int, float)) and not isinstance(v, bool) else "expected a number"


def _vec(n):
    def check(v):
        if not isinstance(v, list) or len(v) != n or any(_num(x) for x in v):
            return f"expected a list of {n} numbers"
        return None
    return check


def _range(v):
    err = _vec(2)(v)
    return err or (None if v[0] < v[1] else "range must be [min, max] with min < max")


def _repo_rel(v):
    if not isinstance(v, str) or not v or v.startswith(("/", "\\")) or re.match(r"^[A-Za-z]:", v) or "\\" in v or ".." in v.split("/"):
        return "expected a repo-relative path with forward slashes"
    return None


def _game_dir(v):
    if not isinstance(v, str) or not re.fullmatch(r"/Game(/[A-Za-z0-9_]+)+", v):
        return "expected a /Game/... folder path"
    return None


def _game_obj(v):
    if not isinstance(v, str) or not re.fullmatch(r"/Game(/[A-Za-z0-9_]+)+", v):
        return "expected a /Game/... package path (no .Object suffix)"
    return None


def _asset_name(v):
    return None if isinstance(v, str) and re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", v) else "expected an asset name"


def _mat_ref(v):
    return None if _asset_name(v) is None or _game_obj(v) is None else "expected a /Game package path or a material name from this profile"


WEAPON = {
    "fbx": (True, _repo_rel),
    "default_material": (True, _mat_ref),
    "slot_rules": (False, ("list", {"match": (True, ("list", str)), "material": (True, _mat_ref)})),
    "length_cm_range": (False, _range),
}
MATERIAL = {
    "name": (True, _asset_name),
    "kind": (True, ("material_instance", "pbr_emissive")),
    "dest": (False, _game_dir),
    # material_instance
    "parent": (False, _game_obj),
    "textures": (False, ("map", _asset_name)),
    "scalars": (False, ("map", _num)),
    "vectors": (False, ("map", _vec(4))),
    # pbr_emissive (a Material with D/N/ARM/E samplers and an emissive gain)
    "base_color": (False, _asset_name),
    "normal": (False, _asset_name),
    "arm": (False, _asset_name),
    "emissive": (False, _asset_name),
    "emissive_gain": (False, _num),
}
SCHEMA = {
    "$doc": (False, str),
    "id": (True, str),
    "gore_config": (True, _repo_rel),
    "rig_profile": (False, _repo_rel),
    "montage_timings": (False, _repo_rel),
    "import": (True, {
        "cleanup": (False, {"delete_assets": (False, ("list", _game_obj)), "delete_folders": (False, ("list", _game_dir))}),
        "mesh": (True, {
            "fbx": (True, _repo_rel),
            "height_cm_range": (True, _range),
            "build_gore_physics_asset": (True, bool),
        }),
        "textures": (True, ("list", {
            "dir": (True, _repo_rel),
            "dest": (False, _game_dir),
            "files": (True, ("map", TEXTURE_MODES)),
        })),
        "materials": (True, ("list", MATERIAL)),
        "skin_material": (True, _asset_name),
        "hand_pose": (False, {"fbx": (True, _repo_rel), "dest": (True, _game_dir)}),
        "socket": (False, {
            "apply": (True, str),
            "verify_grip": (False, {
                "socket": (True, str),
                "cant_deg": (True, _num),
                "palm_in_cm": (True, _num),
                "along_cm": (True, _num),
                "min_axis_dot": (True, _num),
                "max_pos_err_cm": (True, _num),
                "max_wrap_cm": (True, _num),
            }),
        }),
        "weapons_dir": (False, _game_dir),
        "weapons": (False, ("list", WEAPON)),
        "build_niagara_vfx": (False, bool),
        "require_assets": (False, ("list", _game_obj)),
    }),
    "gore": (False, {
        "manifest": (True, _repo_rel),
        "profile_asset": (True, _game_obj),
        "cut_basis": (True, CUT_BASES),
        "stump_tuck_cm": (True, _num),
        "stump_scale": (True, _vec(3)),
        "build_gore_materials": (True, bool),
        "ensure_dropped_weapon_collision": (True, bool),
        "rebuild_enemy_archetypes": (True, bool),
    }),
}


def _check(value, spec, where: str, out: list[str]) -> None:
    if isinstance(spec, dict):
        if not isinstance(value, dict):
            out.append(f"schema: {where}: expected an object")
            return
        for k in value:
            if k not in spec:
                out.append(f"schema: {where}.{k}: unknown key")
        for k, (required, sub) in spec.items():
            if k in value:
                _check(value[k], sub, f"{where}.{k}", out)
            elif required:
                out.append(f"schema: {where}.{k}: missing required key")
    elif isinstance(spec, tuple) and spec and spec[0] in ("list", "map") and len(spec) == 2:
        kind, sub = spec
        if kind == "list":
            if not isinstance(value, list) or not value:
                out.append(f"schema: {where}: expected a non-empty list")
                return
            for i, v in enumerate(value):
                _check(v, sub, f"{where}[{i}]", out)
        else:
            if not isinstance(value, dict) or not value:
                out.append(f"schema: {where}: expected a non-empty object")
                return
            for k, v in value.items():
                _check(v, sub, f"{where}.{k}", out)
    elif isinstance(spec, tuple):
        if value not in spec:
            out.append(f"schema: {where}: {value!r} is not one of {list(spec)}")
    elif isinstance(spec, type):
        if not isinstance(value, spec) or (spec is str and not value):
            out.append(f"schema: {where}: expected {spec.__name__}")
    else:
        err = spec(value)
        if err:
            out.append(f"schema: {where}: {err}")


def _walk(node, path=""):
    """Yield (path, key, value) for every key and leaf in a JSON tree."""
    if isinstance(node, dict):
        for k, v in node.items():
            yield f"{path}.{k}", k, v
            yield from _walk(v, f"{path}.{k}")
    elif isinstance(node, list):
        for i, v in enumerate(node):
            yield from _walk(v, f"{path}[{i}]")


def _norm_obj(s: str) -> str:
    """'/Game/<Pkg>.<Obj>' -> '/Game/<Pkg>' so object and package spellings compare equal."""
    return s.split(".")[0] if s.startswith("/Game/") else s


def _source_listed(path: str, tracked: set[str], sources_doc: str) -> bool:
    if path in tracked or f"`{path}`" in sources_doc:
        return True
    for pat in re.findall(r"`(ArtSource/[^`]+)`", sources_doc):
        m = re.search(r"\{([^}]*)\}", pat)
        options = [pat] if not m else [pat[:m.start()] + o + pat[m.end():] for o in m.group(1).split(",")]
        for o in options:
            if fnmatch.fnmatchcase(path, o) or o.rstrip("/") == path.rstrip("/"):
                return True
    return False


def _game_exists(root: Path, game: str) -> bool:
    base = root / "Content" / game[len("/Game/"):]
    return base.with_suffix(".uasset").exists() or base.is_dir()


def validate(profile: dict, profile_name: str, root: Path = ROOT, tracked: set[str] | None = None) -> list[str]:
    """Return every problem with one profile (empty list = valid)."""
    out: list[str] = []
    _check(profile, SCHEMA, profile_name, out)
    if out:
        return out  # later rules assume the shape is right
    imp = profile["import"]
    if profile["id"] != Path(profile_name).stem:
        out.append(f"id: {profile_name}: id {profile['id']!r} != file stem {Path(profile_name).stem!r}")

    # ref: referenced single sources must exist
    for key in ("gore_config", "rig_profile", "montage_timings"):
        if key in profile and not (root / profile[key]).is_file():
            out.append(f"ref: {profile_name}.{key}: {profile[key]} does not exist")
    if not profile["gore_config"].startswith("Config/Gore/"):
        out.append(f"ref: {profile_name}.gore_config: must be under Config/Gore/")

    # source: ArtSource inputs are gitignored, so they must be listed in docs/ASSET_SOURCES.md
    sources_doc_path = root / "docs" / "ASSET_SOURCES.md"
    sources_doc = sources_doc_path.read_text(encoding="utf-8") if sources_doc_path.exists() else ""
    tracked = tracked or set()
    for where, p in _sources(profile, STEPS):
        if not p.startswith("ArtSource/"):
            out.append(f"source: {profile_name}.{where}: {p} must be under ArtSource/ (generated source art)")
        elif not _source_listed(p, tracked, sources_doc):
            out.append(f"source: {profile_name}.{where}: {p} is not in git and not listed in docs/ASSET_SOURCES.md")

    # local-ref: names resolve inside the profile
    tex_names = {Path(f).stem for t in imp["textures"] for f in t["files"]}
    mat_names = [m["name"] for m in imp["materials"]]
    if len(set(mat_names)) != len(mat_names):
        out.append(f"local-ref: {profile_name}.import.materials: duplicate material name")
    for i, m in enumerate(imp["materials"]):
        w = f"{profile_name}.import.materials[{i}]"
        if m["kind"] == "material_instance":
            need, forbid = ("parent",), ("base_color", "normal", "arm", "emissive", "emissive_gain")
            refs = list(m.get("textures", {}).values())
        else:
            need, forbid = ("base_color", "normal", "arm", "emissive", "emissive_gain"), ("parent", "textures", "scalars", "vectors")
            refs = [m[k] for k in ("base_color", "normal", "arm", "emissive") if k in m]
        out += [f"schema: {w}.{k}: required for kind {m['kind']}" for k in need if k not in m]
        out += [f"schema: {w}.{k}: not allowed for kind {m['kind']}" for k in forbid if k in m]
        out += [f"local-ref: {w}: texture {r!r} is not imported by this profile" for r in refs if r not in tex_names]
        if "parent" in m and not _game_exists(root, m["parent"]):
            out.append(f"game-path: {w}.parent: {m['parent']} not found under Content/")
    if imp["skin_material"] not in mat_names:
        out.append(f"local-ref: {profile_name}.import.skin_material: {imp['skin_material']!r} is not a material in this profile")
    for i, wpn in enumerate(imp.get("weapons", [])):
        for where, ref in [("default_material", wpn["default_material"])] + [
                (f"slot_rules[{j}].material", r["material"]) for j, r in enumerate(wpn.get("slot_rules", []))]:
            w = f"{profile_name}.import.weapons[{i}].{where}"
            if ref.startswith("/Game/"):
                if not _game_exists(root, ref):
                    out.append(f"game-path: {w}: {ref} not found under Content/")
            elif ref not in mat_names:
                out.append(f"local-ref: {w}: {ref!r} is not a material in this profile")
    if imp.get("weapons") and "weapons_dir" not in imp:
        out.append(f"schema: {profile_name}.import.weapons_dir: required when weapons are listed")

    # socket: the applier function must exist in the one socket writer
    if "socket" in imp:
        applier = (root / "tools" / "ue5_apply_socket_contract.py").read_text(encoding="utf-8")
        if not re.search(rf"^def {re.escape(imp['socket']['apply'])}\(", applier, re.M):
            out.append(f"socket: {profile_name}.import.socket.apply: {imp['socket']['apply']!r} is not defined in tools/ue5_apply_socket_contract.py")
        if "verify_grip" in imp["socket"] and "hand_pose" not in imp:
            out.append(f"schema: {profile_name}.import.socket.verify_grip: needs import.hand_pose")

    # gore-dup: nothing that already lives in the gore config may be copied here
    gore_path = root / profile["gore_config"]
    if gore_path.is_file():
        try:
            gore = json.loads(gore_path.read_text(encoding="utf-8"))
        except ValueError as e:
            out.append(f"ref: {profile_name}.gore_config: cannot parse {profile['gore_config']}: {e}")
            gore = None
        if gore is not None:
            gore_keys = {k for _, k, _ in _walk(gore)}
            gore_strs = {_norm_obj(v) for _, _, v in _walk(gore) if isinstance(v, str) and len(v) > 3}
            for kpath, k, v in _walk(profile):
                if k in gore_keys and not k.startswith("$"):
                    out.append(f"gore-dup: {profile_name}{kpath}: key {k!r} lives in {profile['gore_config']}; reference it, don't copy it")
                vals = v if isinstance(v, list) else [v]
                for s in vals:
                    if isinstance(s, str) and _norm_obj(s) in gore_strs:
                        out.append(f"gore-dup: {profile_name}{kpath}: value {s!r} lives in {profile['gore_config']}")
    return out


def _sources(profile: dict, steps) -> list[tuple[str, str]]:
    """(where, repo-relative path) of every generated source input the given steps read."""
    imp, srcs = profile["import"], []
    if "import" in steps:
        srcs.append(("import.mesh.fbx", imp["mesh"]["fbx"]))
        srcs += [(f"import.textures[{i}].files.{f}", f"{t['dir'].rstrip('/')}/{f}")
                 for i, t in enumerate(imp["textures"]) for f in t["files"]]
        if "hand_pose" in imp:
            srcs.append(("import.hand_pose.fbx", imp["hand_pose"]["fbx"]))
        srcs += [(f"import.weapons[{i}].fbx", w["fbx"]) for i, w in enumerate(imp.get("weapons", []))]
    if "gore" in steps and "gore" in profile:
        srcs.append(("gore.manifest", profile["gore"]["manifest"]))
    return srcs


def missing_local_sources(profile: dict, steps, root: Path = ROOT) -> list[str]:
    """Generated sources are gitignored and live only on the PC that built them, so CI never checks they exist.
    The entry point calls this before importing anything. Includes the FBXs named by the gore manifest."""
    missing = [p for _, p in _sources(profile, steps) if not (root / p).is_file()]
    if "gore" in steps and "gore" in profile and profile["gore"]["manifest"] not in missing:
        manifest = json.loads((root / profile["gore"]["manifest"]).read_text(encoding="utf-8"))
        for zid, mz in sorted(manifest.get("zones", {}).items()):
            for key in ("stump_fbx", "gib_fbx"):
                if key not in mz:
                    missing.append(f"{profile['gore']['manifest']} zones.{zid}.{key} (not in manifest)")
                elif not (root / mz[key]).is_file():
                    missing.append(mz[key])
    return missing


def load(creature_id: str, root: Path = ROOT, tracked: set[str] | None = None) -> dict:
    """Load and validate Config/Creatures/<id>.json; raise ProfileError listing every problem."""
    path = root / PROFILE_DIR / f"{creature_id}.json"
    if not path.is_file():
        known = sorted(p.stem for p in (root / PROFILE_DIR).glob("*.json"))
        raise ProfileError([f"ref: {PROFILE_DIR}/{creature_id}.json does not exist (profiles: {known})"])
    try:
        profile = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as e:
        raise ProfileError([f"schema: {path.name}: invalid JSON: {e}"])
    problems = validate(profile, path.name, root, tracked)
    if problems:
        raise ProfileError(problems)
    return profile


def load_gore_config(profile: dict, root: Path = ROOT) -> dict:
    return json.loads((root / profile["gore_config"]).read_text(encoding="utf-8"))


def parse_steps(text: str, profile: dict | None = None) -> list[str]:
    """'import,gore' -> ['import', 'gore'] in canonical order. Unknown/reserved/duplicate steps raise ValueError."""
    steps = [s.strip() for s in (text or "").split(",") if s.strip()]
    if not steps:
        raise ValueError(f"no steps given; valid steps: {', '.join(STEPS)}")
    for s in steps:
        if s in RESERVED_STEPS:
            raise ValueError(f"step '{s}' not yet: {RESERVED_STEPS[s]}")
        if s not in STEPS:
            raise ValueError(f"unknown step '{s}'; valid steps: {', '.join(STEPS)}")
    if len(set(steps)) != len(steps):
        raise ValueError(f"duplicate step in {text!r}")
    if profile is not None and "gore" in steps and "gore" not in profile:
        raise ValueError("step 'gore' requested but the profile has no 'gore' section")
    return [s for s in STEPS if s in steps]
