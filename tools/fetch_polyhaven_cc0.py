"""
Ashen Spire — CC0 Photo-Scanned PBR & Model Fetcher (Poly Haven Open API)
Queries api.polyhaven.com dynamically for verified CC0 medieval stone, cobblestone, mud,
wood, iron textures (2K) and photo-scanned 3D prop models (glTF) into assets/pbr/.
"""

import json
import os
import sys
import urllib.request

USER_AGENT = "AshenSpirePipeline/1.0 (Godot4-Local-Dev)"
OUT_ROOT = os.path.join(os.getcwd(), "assets", "pbr")


def fetch_json(url: str) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def download_file(url: str, dst: str):
    if os.path.exists(dst) and os.path.getsize(dst) > 1024:
        return
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=60) as resp, open(dst, "wb") as f:
        while True:
            chunk = resp.read(65536)
            if not chunk:
                break
            f.write(chunk)


def find_best_asset(catalog: dict, preferred_ids: list[str], required_keywords: list[str]) -> str | None:
    for pid in preferred_ids:
        if pid in catalog:
            return pid
    best_id = None
    best_score = -1
    for aid, meta in catalog.items():
        hay = " ".join([
            aid.lower(),
            meta.get("name", "").lower(),
            " ".join(meta.get("categories", [])).lower(),
            " ".join(meta.get("tags", [])).lower(),
        ])
        score = sum(1 for kw in required_keywords if kw in hay)
        if score > best_score:
            best_score = score
            best_id = aid
    return best_id if best_score > 0 else None


def download_pbr_texture(asset_id: str, slot_name: str):
    files = fetch_json(f"https://api.polyhaven.com/files/{asset_id}")
    dst_dir = os.path.join(OUT_ROOT, "textures", slot_name)
    os.makedirs(dst_dir, exist_ok=True)

    # Prefer 2k jpg/png for Diffuse, nor_gl, Rough, AO
    map_aliases = {
        "albedo": ["Diffuse", "col", "albedo"],
        "normal": ["nor_gl"],
        "roughness": ["Rough"],
        "ao": ["AO"],
        "disp": ["Displacement"],
    }
    downloaded = {}
    for target_key, candidates in map_aliases.items():
        for cname in candidates:
            if cname in files:
                res_dict = files[cname]
                res = "2k" if "2k" in res_dict else ("1k" if "1k" in res_dict else next(iter(res_dict)))
                fmt_dict = res_dict[res]
                fmt = "jpg" if "jpg" in fmt_dict else ("png" if "png" in fmt_dict else next(iter(fmt_dict)))
                url = fmt_dict[fmt]["url"]
                out_path = os.path.join(dst_dir, f"{target_key}.{fmt}")
                download_file(url, out_path)
                downloaded[target_key] = out_path
                break
    print(f"[TEXTURE] {slot_name} <- {asset_id}: {list(downloaded.keys())}")
    return downloaded


def download_gltf_model(asset_id: str, slot_name: str):
    files = fetch_json(f"https://api.polyhaven.com/files/{asset_id}")
    if "gltf" not in files:
        print(f"[MODEL] {asset_id} has no gltf")
        return None
    res_dict = files["gltf"]
    res = "2k" if "2k" in res_dict else ("1k" if "1k" in res_dict else next(iter(res_dict)))
    gltf_entry = res_dict[res]["gltf"]

    dst_dir = os.path.join(OUT_ROOT, "models", slot_name)
    os.makedirs(dst_dir, exist_ok=True)

    main_url = gltf_entry["url"]
    main_name = os.path.basename(main_url.split("?")[0])
    main_path = os.path.join(dst_dir, f"{slot_name}.gltf")
    download_file(main_url, main_path)

    # Download included .bin and texture files preserving relative paths
    for rel_path, info in gltf_entry.get("include", {}).items():
        sub_dst = os.path.join(dst_dir, rel_path)
        download_file(info["url"], sub_dst)

    print(f"[MODEL] {slot_name} <- {asset_id} ({len(gltf_entry.get('include', {}))} deps)")
    return main_path


def main():
    os.makedirs(OUT_ROOT, exist_ok=True)
    textures = fetch_json("https://api.polyhaven.com/assets?t=textures")
    models = fetch_json("https://api.polyhaven.com/assets?t=models")

    tex_targets = [
        ("stone_wall", ["castle_wall_slates", "stone_wall", "castle_brick_02_red", "medieval_blocks_05"], ["castle", "stone", "wall", "medieval"]),
        ("cobble_floor", ["mossy_cobblestone", "patterned_cobblestone_02", "cobblestone_floor_08"], ["cobblestone", "moss", "stone", "paving"]),
        ("mud_grime", ["mud_cracked_dry_03", "forest_floor", "brown_mud_02", "dirt_floor"], ["mud", "dirt", "soil", "moss"]),
        ("aged_wood", ["dark_wood", "wood_planks", "weathered_planks", "medieval_wood"], ["wood", "planks", "oak", "weathered"]),
        ("rusted_iron", ["rusty_metal_04", "rust_coarse_01", "corrugated_iron"], ["rust", "iron", "metal"]),
    ]

    for slot, prefs, kws in tex_targets:
        aid = find_best_asset(textures, prefs, kws)
        if aid:
            download_pbr_texture(aid, slot)

    model_targets = [
        ("stone_boulders", ["rock_boulder_dry_01", "moss_covered_rock", "stone_01"], ["rock", "stone", "boulder", "moss"]),
        ("wooden_barrel", ["wooden_barrel_01", "wine_barrel_01", "barrel_01"], ["barrel", "wood"]),
        ("wooden_crate", ["wooden_crate_01", "crate_01"], ["crate", "wood", "box"]),
        ("medieval_lantern", ["medieval_lantern", "lantern_01", "oil_lamp"], ["lantern", "lamp", "medieval"]),
    ]

    for slot, prefs, kws in model_targets:
        aid = find_best_asset(models, prefs, kws)
        if aid:
            download_gltf_model(aid, slot)

    print("POLYHAVEN_FETCH_COMPLETE")


if __name__ == "__main__":
    main()
