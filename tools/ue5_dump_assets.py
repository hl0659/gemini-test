"""Read-only, deterministic JSON dump of every asset under one or more /Game folders (C3 phase 0).

Runs inside UnrealEditor-Cmd via tools/run_ue_python.ps1. It never saves or modifies an asset:
it only loads assets and reads properties. Compare two dumps with tools/diff_asset_dump.py.

Args (via run_ue_python.ps1 -ScriptArgs, read from ASHEN_SCRIPT_ARGS as a JSON list):
    --out <file.json>                  output path (deleted first so a stale dump can never be graded)
    --folders <folder> ...             /Game folders to dump (recursive), e.g. /Game/Data/AI
    --folders-json <file.json>         or a JSON list of folders
Prints ASSET_DUMP_OK only on success. Any load failure, empty folder or read error raises (no marker).

Dumped per asset (floats rounded per ROUNDING below; -0.0 is normalised to 0.0):
  all: class. Static/skeletal meshes: LOD count, per-LOD triangles (static) or vertices+triangles (skeletal),
  material slots (name + assigned material), bounds. Skeletal meshes: skeleton, bone names/count, sockets
  (mesh + skeleton, keyed by name), physics asset, morph targets. Skeletons: bone names.
  Material instances: parent + scalar/vector/texture overrides + static switch values.
  Textures: size, compression, sRGB, LOD group, mip gen. Ashen data assets (gore profile, visual profile,
  archetype, loot table, any other /Script/Ashen* class): every Python-visible UPROPERTY via reflection
  (soft/hard object refs as path strings). DataTables: rows as exported JSON. Everything else: class only.
Not readable from Python in UE 5.9 (so not dumped): PhysicsAsset bodies/constraints, StaticMesh sockets.
"""
import argparse
import json
import math
import os

import unreal

FORMAT = "ashen-asset-dump/1"
# Decimal places. cm = positions/bounds (0.01 cm), deg = rotators, quat = quaternion components,
# scalar = every other float (scale, MI scalars, data-asset floats).
ROUNDING = {"cm": 2, "deg": 3, "quat": 5, "scalar": 4}
MAX_DEPTH = 8


def _round(x, kind="scalar"):
    v = round(float(x), ROUNDING[kind])
    if v == 0.0 or math.isnan(v):  # normalise -0.0 (and keep NaN visible as a string)
        return "nan" if math.isnan(v) else 0.0
    return v


def _vec(v, kind="cm"):
    return [_round(v.x, kind), _round(v.y, kind), _round(v.z, kind)]


def _rot(r):
    out = []
    for c in (r.roll, r.pitch, r.yaw):
        c = _round(c, "deg")
        out.append(180.0 if c == -180.0 else c)
    return out  # [roll, pitch, yaw]


def _quat(q):
    comps = [q.x, q.y, q.z, q.w]
    # q and -q are the same rotation; pick the sign whose first non-zero component (w first) is positive.
    for c in (q.w, q.x, q.y, q.z):
        if abs(c) > 1e-9:
            if c < 0:
                comps = [-c2 for c2 in comps]
            break
    return [_round(c, "quat") for c in comps]


def _path(obj):
    return None if obj is None else str(obj.get_path_name())


def _enum_name(e):
    return str(e.name) if hasattr(e, "name") else str(e)


def _py_props(cls_or_obj):
    """Python-visible UPROPERTY names (getset descriptors) declared on unreal-generated types, sorted."""
    names = set()
    t = cls_or_obj if isinstance(cls_or_obj, type) else type(cls_or_obj)
    for k in t.__mro__:
        if k.__name__ in ("Object", "StructBase", "_ObjectBase", "_WrapperBase", "object"):
            continue
        for n, v in k.__dict__.items():
            if not n.startswith("_") and type(v).__name__ == "getset_descriptor":
                names.add(n)
    return sorted(names)


def _value(v, owner_path, depth=0):
    """Reflection value -> JSON-safe, deterministic value."""
    if depth > MAX_DEPTH:
        raise RuntimeError(f"value nesting deeper than {MAX_DEPTH} under {owner_path}")
    if v is None:
        return None
    if isinstance(v, bool):
        return v
    if isinstance(v, int) and not isinstance(v, unreal.EnumBase):
        return v
    if isinstance(v, float):
        return _round(v)
    if isinstance(v, str):
        return v
    if isinstance(v, (unreal.Name, unreal.Text)):
        return str(v)
    if isinstance(v, unreal.EnumBase):
        return _enum_name(v)
    if isinstance(v, unreal.Vector):
        return _vec(v, "scalar")
    if isinstance(v, unreal.Rotator):
        return _rot(v)
    if isinstance(v, unreal.Quat):
        return _quat(v)
    if isinstance(v, unreal.Transform):
        return {"rotation_quat_xyzw": _quat(v.rotation), "translation": _vec(v.translation, "cm"),
                "scale": _vec(v.scale3d, "scalar")}
    if isinstance(v, unreal.LinearColor):
        return [_round(v.r), _round(v.g), _round(v.b), _round(v.a)]
    if isinstance(v, unreal.SoftObjectPath):
        return str(v.export_text())
    if isinstance(v, unreal.Class):
        return _path(v)
    if isinstance(v, unreal.Object):
        # Instanced sub-objects owned by the asset are expanded; references to other assets are paths.
        if owner_path and str(v.get_path_name()).startswith(owner_path + ":"):
            return {"__class": v.get_class().get_name(), **_reflect(v, owner_path, depth + 1)}
        return _path(v)
    if isinstance(v, unreal.Map):
        items = [(_value(k, owner_path, depth + 1), _value(val, owner_path, depth + 1)) for k, val in v.items()]
        return {json.dumps(k, sort_keys=True) if not isinstance(k, str) else k: val
                for k, val in sorted(items, key=lambda kv: json.dumps(kv[0], sort_keys=True))}
    if isinstance(v, unreal.Set):
        return sorted((_value(x, owner_path, depth + 1) for x in v), key=lambda x: json.dumps(x, sort_keys=True))
    if isinstance(v, (unreal.Array, list, tuple)):
        return [_value(x, owner_path, depth + 1) for x in v]
    if isinstance(v, unreal.StructBase):
        props = _py_props(v)
        if not props:
            return str(v.export_text())
        return {p: _value(v.get_editor_property(p), owner_path, depth + 1) for p in props}
    raise RuntimeError(f"unhandled value type {type(v).__name__} under {owner_path}")


def _reflect(obj, owner_path, depth=0):
    return {p: _value(obj.get_editor_property(p), owner_path, depth) for p in _py_props(obj)}


def _bounds(b):
    return {"origin": _vec(b.origin), "box_extent": _vec(b.box_extent), "sphere_radius": _round(b.sphere_radius, "cm")}


def _slots(mats):
    return [{"slot": str(m.get_editor_property("material_slot_name")),
             "material": _path(m.get_editor_property("material_interface"))} for m in mats]


def _ref_bones(skeleton):
    pose = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    return [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]


def _dynmesh_triangles(skm, lod):
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    req = unreal.GeometryScriptMeshReadLOD()
    req.set_editor_property("lod_index", lod)
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(skm, dm, opts, req)
    return int(unreal.GeometryScript_MeshQueries.get_num_triangle_i_ds(dm))


def dump_static_mesh(sm):
    n = sm.get_num_lods()
    nanite = sm.get_editor_property("nanite_settings")
    return {"lod_count": n, "triangles_per_lod": [sm.get_num_triangles(i) for i in range(n)],
            "material_slots": _slots(sm.get_editor_property("static_materials")),
            "bounds": _bounds(sm.get_bounds()), "nanite_enabled": bool(nanite.get_editor_property("enabled"))}


def dump_skeletal_mesh(skm):
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    n = sub.get_lod_count(skm)
    skel = skm.get_editor_property("skeleton")
    sockets = {}
    for i in range(skm.num_sockets()):
        s = skm.get_socket_by_index(i)
        name = str(s.get_editor_property("socket_name"))
        if name in sockets:
            raise RuntimeError(f"duplicate socket name {name} on {_path(skm)}")
        sockets[name] = {"bone": str(s.get_editor_property("bone_name")),
                         "location": _vec(s.get_editor_property("relative_location")),
                         "rotation_rpy": _rot(s.get_editor_property("relative_rotation")),
                         "scale": _vec(s.get_editor_property("relative_scale"), "scalar")}
    bones = _ref_bones(skel)
    return {"lod_count": n,
            "vertices_per_lod": [sub.get_num_verts(skm, i) for i in range(n)],
            "triangles_per_lod": [_dynmesh_triangles(skm, i) for i in range(n)],
            "material_slots": _slots(skm.get_editor_property("materials")),
            "bounds": _bounds(skm.get_bounds()), "skeleton": _path(skel),
            "bone_count": len(bones), "bones": bones, "sockets": dict(sorted(sockets.items())),
            "physics_asset": _path(skm.get_editor_property("physics_asset")),
            "morph_targets": sorted(str(m) for m in skm.get_all_morph_target_names())}


def _param_key(info):
    name = str(info.get_editor_property("name"))
    assoc = info.get_editor_property("association")
    if _enum_name(assoc) != "GLOBAL_PARAMETER":
        name += f"@{_enum_name(assoc)}{info.get_editor_property('index')}"
    return name


def dump_material_instance(mi):
    mel = unreal.MaterialEditingLibrary
    scal = {_param_key(p.parameter_info): _round(p.parameter_value) for p in mi.get_editor_property("scalar_parameter_values")}
    vec = {_param_key(p.parameter_info): _value(p.parameter_value, "") for p in mi.get_editor_property("vector_parameter_values")}
    tex = {_param_key(p.parameter_info): _path(p.parameter_value) for p in mi.get_editor_property("texture_parameter_values")}
    sw = {str(n): bool(mel.get_material_instance_static_switch_parameter_value(mi, n))
          for n in mel.get_static_switch_parameter_names(mi)}
    return {"parent": _path(mi.get_editor_property("parent")), "scalar_params": dict(sorted(scal.items())),
            "vector_params": dict(sorted(vec.items())), "texture_params": dict(sorted(tex.items())),
            "static_switches": dict(sorted(sw.items()))}


def dump_texture(t):
    out = {"compression": _enum_name(t.get_editor_property("compression_settings")),
           "srgb": bool(t.get_editor_property("srgb")), "lod_group": _enum_name(t.get_editor_property("lod_group")),
           "mip_gen": _enum_name(t.get_editor_property("mip_gen_settings"))}
    if isinstance(t, unreal.Texture2D):
        out["size"] = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
    return out


def dump_data_table(dt):
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(dt))
    return {"row_struct": _path(dt.get_editor_property("row_struct")),
            "rows": {r["Name"]: r for r in sorted(rows, key=lambda r: r["Name"])}}


def dump_asset(obj, cls_path):
    path = _path(obj).split(".")[0]
    rec = {"class": cls_path}
    if isinstance(obj, unreal.StaticMesh):
        rec.update(dump_static_mesh(obj))
    elif isinstance(obj, unreal.SkeletalMesh):
        rec.update(dump_skeletal_mesh(obj))
    elif isinstance(obj, unreal.Skeleton):
        bones = _ref_bones(obj)
        rec.update({"bone_count": len(bones), "bones": bones})
    elif isinstance(obj, unreal.MaterialInstanceConstant):
        rec.update(dump_material_instance(obj))
    elif isinstance(obj, unreal.Texture):
        rec.update(dump_texture(obj))
    elif isinstance(obj, unreal.DataTable):
        rec.update(dump_data_table(obj))
    elif isinstance(obj, unreal.DataAsset) and cls_path.startswith("/Script/Ashen"):
        rec["properties"] = _reflect(obj, _path(obj))
    else:
        rec["detail"] = "class_only"
    return path, rec


def main():
    ap = argparse.ArgumentParser(prog="ue5_dump_assets.py")
    ap.add_argument("--out", required=True)
    ap.add_argument("--folders", nargs="*", default=[])
    ap.add_argument("--folders-json")
    args = ap.parse_args(json.loads(os.environ.get("ASHEN_SCRIPT_ARGS", "[]")))
    # The editor's working directory is the engine's Binaries folder: resolve relative paths from the repo root.
    repo = os.environ.get("ASHEN_REPO_ROOT") or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args.out = os.path.join(repo, args.out)
    if args.folders_json:
        args.folders_json = os.path.join(repo, args.folders_json)
    folders = list(args.folders)
    if args.folders_json:
        with open(args.folders_json, encoding="utf-8") as f:
            folders += json.load(f)
    folders = sorted(set(f.rstrip("/") for f in folders))
    if not folders or not all(f.startswith("/Game/") for f in folders):
        raise RuntimeError(f"[ASSET_DUMP] need one or more /Game/... folders, got {folders}")
    if os.path.exists(args.out):
        os.remove(args.out)

    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    reg.scan_paths_synchronous(folders, True)
    dirty_before = {str(p.get_name()) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    assets = {}
    for folder in folders:
        found = sorted(reg.get_assets_by_path(folder, recursive=True), key=lambda a: str(a.package_name))
        if not found:
            raise RuntimeError(f"[ASSET_DUMP] 0 assets under {folder}")
        for ad in found:
            pkg = str(ad.package_name)
            obj = unreal.EditorAssetLibrary.load_asset(pkg)
            if obj is None:
                raise RuntimeError(f"[ASSET_DUMP] failed to load {pkg}")
            cls = ad.asset_class_path
            cls_path = f"{cls.package_name}.{cls.asset_name}"
            path, rec = dump_asset(obj, cls_path)
            if path in assets:
                raise RuntimeError(f"[ASSET_DUMP] two assets map to {path}")
            assets[path] = rec
        unreal.log(f"[ASSET_DUMP] {folder}: {len(found)} assets")
    dirty_after = {str(p.get_name()) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    newly_dirty = sorted(dirty_after - dirty_before)
    if newly_dirty:  # Loading must not dirty anything; we never save, but report it loudly.
        unreal.log_warning(f"[ASSET_DUMP] packages dirtied in memory by loading (not saved): {newly_dirty}")

    doc = {"format": FORMAT, "rounding": ROUNDING, "folders": folders, "assets": dict(sorted(assets.items()))}
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, indent=1, sort_keys=True, ensure_ascii=True, allow_nan=False)
        f.write("\n")
    unreal.log(f"[ASSET_DUMP] wrote {len(assets)} assets from {len(folders)} folder(s) to {args.out}")
    unreal.log("ASSET_DUMP_OK")


main()
