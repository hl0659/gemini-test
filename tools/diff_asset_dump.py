#!/usr/bin/env python3
"""Compare two tools/ue5_dump_assets.py dumps. Pure Python, no UE.

    python tools/diff_asset_dump.py OLD.json NEW.json [--tolerance tol.json]

Exit 0 = identical (after optional float tolerance), 1 = any difference, 2 = bad input.
Prints one line per difference: <asset>  <field path>: <old> -> <new>.

Default is exact comparison of the already-rounded values. A tolerance file is JSON:
    {"fields": {"<fnmatch pattern on 'asset:field'>": <abs tolerance>, ...}}
e.g. {"fields": {"*:bounds.*": 0.02}}. Tolerances apply only to numbers; first matching pattern wins.
"""
import argparse
import fnmatch
import json
import sys

FORMAT = "ashen-asset-dump/1"
_MISSING = object()


def _load(path):
    with open(path, encoding="utf-8") as f:
        doc = json.load(f)
    if not isinstance(doc, dict) or doc.get("format") != FORMAT or not isinstance(doc.get("assets"), dict):
        raise ValueError(f"{path}: not an {FORMAT} dump")
    return doc


def _flatten(value, prefix, out):
    if isinstance(value, dict):
        if not value:
            out[prefix] = {}
        for k in sorted(value):
            _flatten(value[k], f"{prefix}.{k}" if prefix else str(k), out)
    elif isinstance(value, list):
        out[f"{prefix}.length" if prefix else "length"] = len(value)
        for i, v in enumerate(value):
            _flatten(v, f"{prefix}[{i}]", out)
    else:
        out[prefix] = value
    return out


def _tolerance(tols, asset, field):
    key = f"{asset}:{field}"
    for pat, tol in tols:
        if fnmatch.fnmatchcase(key, pat):
            return tol
    return 0.0


def _num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def _fmt(v):
    return "<missing>" if v is _MISSING else json.dumps(v, sort_keys=True)


def diff_dumps(old, new, tols=()):
    """Return a list of human-readable difference lines (empty = identical)."""
    lines = []
    for key in ("rounding", "folders"):
        if old.get(key) != new.get(key):
            lines.append(f"<dump>  {key}: {_fmt(old.get(key))} -> {_fmt(new.get(key))}")
    oa, na = old["assets"], new["assets"]
    for asset in sorted(set(oa) | set(na)):
        if asset not in na:
            lines.append(f"{asset}  MISSING in new dump (class {oa[asset].get('class')})")
            continue
        if asset not in oa:
            lines.append(f"{asset}  EXTRA in new dump (class {na[asset].get('class')})")
            continue
        fo, fn = _flatten(oa[asset], "", {}), _flatten(na[asset], "", {})
        for field in sorted(set(fo) | set(fn)):
            a, b = fo.get(field, _MISSING), fn.get(field, _MISSING)
            if a is not _MISSING and b is not _MISSING and type(a) is type(b) and a == b:
                continue
            if _num(a) and _num(b):
                tol = _tolerance(tols, asset, field)
                if a == b or (tol > 0 and abs(a - b) <= tol):
                    continue
            lines.append(f"{asset}  {field}: {_fmt(a)} -> {_fmt(b)}")
    return lines


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("old")
    ap.add_argument("new")
    ap.add_argument("--tolerance", help="JSON file: {\"fields\": {pattern: abs_tolerance}}")
    args = ap.parse_args(argv)
    try:
        old, new = _load(args.old), _load(args.new)
        tols = []
        if args.tolerance:
            with open(args.tolerance, encoding="utf-8") as f:
                fields = json.load(f).get("fields", {})
            for pat, tol in fields.items():
                if not _num(tol) or tol < 0:
                    raise ValueError(f"tolerance for {pat!r} must be a non-negative number")
                tols.append((pat, float(tol)))
    except (OSError, ValueError) as e:
        print(f"ASSET_DIFF_ERROR {e}")
        return 2
    lines = diff_dumps(old, new, tols)
    for line in lines:
        print(line)
    if lines:
        assets = len({ln.split("  ", 1)[0] for ln in lines})
        print(f"ASSET_DIFF_FAIL {len(lines)} difference(s) in {assets} asset(s)")
        return 1
    print(f"ASSET_DIFF_SAME {len(old['assets'])} assets identical")
    return 0


if __name__ == "__main__":
    sys.exit(main())
