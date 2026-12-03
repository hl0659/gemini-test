#!/usr/bin/env python3
"""
Ashen Spire — Zero-Auth Poly Haven CC0 Texture & HDRI Fetcher
-------------------------------------------------------------
Searches and downloads CC0 PBR textures / HDRIs from api.polyhaven.com
with zero API keys or browser friction, ready to feed directly into pack_pbr.py.

Usage:
  # Search dark stone textures:
  python tools/pipeline/fetch_cc0.py search --type textures --query "castle stone" --limit 10

  # Download 2K DirectX PBR maps for a texture ID:
  python tools/pipeline/fetch_cc0.py download --id stone_wall_04 --res 2k --out ArtSource/Textures/CC0/stone_wall_04
"""

from __future__ import annotations

import argparse
import json
import sys
import urllib.request
from pathlib import Path

API_BASE = "https://api.polyhaven.com"
UA = {"User-Agent": "AshenSpirePipeline/1.0 (UE5.8)"}


def fetch_json(url: str) -> dict:
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def download_file(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=60) as resp, open(dest, "wb") as f:
        while True:
            chunk = resp.read(65536)
            if not chunk:
                break
            f.write(chunk)


def cmd_search(args: argparse.Namespace) -> int:
    data = fetch_json(f"{API_BASE}/assets?t={args.type}")
    terms = [t.lower() for t in args.query.split() if t.strip()]
    matches = []
    for asset_id, meta in data.items():
        haystack = " ".join([
            asset_id,
            str(meta.get("name", "")),
            " ".join(meta.get("tags", [])),
            " ".join(meta.get("categories", [])),
        ]).lower()
        if all(t in haystack for t in terms):
            matches.append({
                "id": asset_id,
                "name": meta.get("name", asset_id),
                "categories": meta.get("categories", []),
                "tags": meta.get("tags", [])[:8],
                "downloads": meta.get("download_count", 0),
            })
    matches.sort(key=lambda x: x["downloads"], reverse=True)
    print(json.dumps({"status": "PASS", "count": len(matches), "results": matches[: args.limit]}, indent=2))
    return 0


def cmd_download(args: argparse.Namespace) -> int:
    files_meta = fetch_json(f"{API_BASE}/files/{args.id}")
    out_dir: Path = args.out
    out_dir.mkdir(parents=True, exist_ok=True)
    downloaded = {}

    if args.type == "hdris":
        hdri_res = files_meta.get("hdri", {}).get(args.res, {})
        fmt = "exr" if "exr" in hdri_res else next(iter(hdri_res.keys()), None)
        if not fmt:
            print(json.dumps({"status": "FAIL", "error": f"No HDRI resolution '{args.res}' for {args.id}"}))
            return 1
        url = hdri_res[fmt]["url"]
        dest = out_dir / f"{args.id}_{args.res}.{fmt}"
        download_file(url, dest)
        downloaded["hdri"] = str(dest)
    else:
        # Prefer DirectX normal ('nor_dx') + packed 'arm' + 'Diffuse' for UE 5.8
        preferred_maps = ["Diffuse", "nor_dx", "nor_gl", "arm", "Rough", "AO", "Metal", "Displacement"]
        for mkey in preferred_maps:
            if mkey not in files_meta:
                continue
            if mkey == "nor_gl" and "nor_dx" in downloaded:
                continue
            res_map = files_meta[mkey].get(args.res)
            if not res_map:
                continue
            fmt = "png" if "png" in res_map else ("jpg" if "jpg" in res_map else next(iter(res_map.keys()), None))
            if not fmt:
                continue
            url = res_map[fmt]["url"]
            fname = Path(url.split("?")[0]).name
            dest = out_dir / fname
            download_file(url, dest)
            downloaded[mkey] = str(dest)

    if not downloaded:
        print(json.dumps({"status": "FAIL", "error": f"No downloadable maps found for {args.id} at {args.res}"}))
        return 1

    print(json.dumps({"status": "PASS", "id": args.id, "res": args.res, "files": downloaded}, indent=2))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Poly Haven CC0 asset fetcher")
    sub = ap.add_subparsers(dest="cmd", required=True)

    sp_s = sub.add_parser("search", help="Search CC0 assets")
    sp_s.add_argument("--type", choices=["textures", "hdris", "models"], default="textures")
    sp_s.add_argument("--query", type=str, required=True)
    sp_s.add_argument("--limit", type=int, default=12)

    sp_d = sub.add_parser("download", help="Download a CC0 asset by ID")
    sp_d.add_argument("--id", type=str, required=True)
    sp_d.add_argument("--type", choices=["textures", "hdris"], default="textures")
    sp_d.add_argument("--res", type=str, default="2k", help="1k, 2k, 4k")
    sp_d.add_argument("--out", type=Path, required=True)

    args = ap.parse_args()
    return cmd_search(args) if args.cmd == "search" else cmd_download(args)


if __name__ == "__main__":
    sys.exit(main())
