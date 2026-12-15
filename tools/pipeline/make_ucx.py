#!/usr/bin/env python3
"""
Ashen Spire — Automatic UCX Convex Collision & Mesh Prep CLI
------------------------------------------------------------
Generates watertight, concavity-preserving UE 5.9 `UCX_*` collision hulls from any
static mesh (.glb/.obj/.stl):
  - Default backend (`--backend hullyeah`): pure-Rust/WASM `hullyeah-3d` (~225 ms,
    preserves part names & MI_Ashen_* materials, imports directly as native UE 5.9
    convex collision elements).
  - Fallback backend (`--backend coacd`): Python SIGGRAPH CoACD + trimesh (slower,
    strips material names, requires `tools/pipeline/.venv`).

Usage:
  python tools/pipeline/make_ucx.py \
      --input ArtSource/Exports/CryptKit/SM_Crypt_DoorArch_01.glb \
      --out ArtSource/Exports/CryptKit/SM_Crypt_DoorArch_01_ucx.glb \
      --threshold 0.05 \
      --max-hulls 16
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)


def find_hullyeah_cli() -> str:
    for candidate in ("hullyeah-3d", "hullyeah"):
        found = shutil.which(candidate)
        if found:
            return found
    appdata = os.environ.get("APPDATA")
    if appdata:
        for name in ("hullyeah-3d.cmd", "hullyeah.cmd"):
            p = Path(appdata) / "npm" / name
            if p.exists():
                return str(p)
    raise FileNotFoundError(
        "hullyeah-3d CLI not found on PATH or %APPDATA%\\npm. Install via: npm install -g hullyeah-3d"
    )


def run_hullyeah_backend(args: argparse.Namespace) -> int:
    cli = find_hullyeah_cli()
    if not args.input.exists():
        raise FileNotFoundError(f"Input mesh not found: {args.input}")
    if args.out.suffix.lower() != ".glb":
        raise ValueError(f"Hullyeah UCX backend requires .glb output (got {args.out.suffix})")

    ops = ["weld(eps=1e-4)"]
    if abs(args.scale - 1.0) > 1e-6:
        ops.append(f"scale({args.scale})")
    if args.decimate > 0:
        ops.append(f"decimate(tris={args.decimate})")
    if args.xatlas_uv:
        ops.append("uv_pack(angle=45, margin=0.01)")
    ops.append(f"decompose(max_hulls={args.max_hulls}, concavity={args.threshold}, max_verts=32)")
    hull_script = " | ".join(ops) + "\n"

    args.out.parent.mkdir(parents=True, exist_ok=True)
    if args.out.exists():
        args.out.unlink()

    with tempfile.NamedTemporaryFile("w", suffix=".hull", encoding="utf-8", delete=False) as tf:
        tf.write(hull_script)
        script_path = Path(tf.name)

    try:
        cmd = [cli, "eval", "--load", str(args.input), "--out", str(args.out), str(script_path)]
        proc = subprocess.run(cmd, capture_output=True, text=True, **hidden_popen_kwargs())
    finally:
        script_path.unlink(missing_ok=True)

    if proc.returncode != 0 or not args.out.exists():
        sys.stderr.write(proc.stdout + "\n" + proc.stderr + "\n")
        raise RuntimeError(f"hullyeah-3d failed (exit={proc.returncode})")

    data = args.out.read_bytes()
    jlen = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20 : 20 + jlen].decode("utf-8"))
    nodes = [n.get("name", "") for n in gltf.get("nodes", [])]
    ucx_nodes = [n for n in nodes if n.startswith("UCX_")]
    if not ucx_nodes:
        raise RuntimeError(f"hullyeah-3d produced 0 UCX_* nodes in {args.out}")

    print(json.dumps({
        "status": "PASS",
        "backend": "hullyeah",
        "input": str(args.input),
        "output": str(args.out),
        "mesh_name": args.mesh_name or args.input.stem,
        "ucx_hull_count": len(ucx_nodes),
        "ucx_nodes": ucx_nodes,
        "materials": [m.get("name") for m in gltf.get("materials", [])],
    }, indent=2))
    return 0


def load_combined_mesh(path: Path):
    import trimesh

    loaded = trimesh.load(path, force="scene")
    if isinstance(loaded, trimesh.Trimesh):
        return loaded
    if isinstance(loaded, trimesh.Scene):
        meshes = []
        for node_name in loaded.graph.nodes_geometry:
            matrix, geom_name = loaded.graph[node_name]
            geom = loaded.geometry[geom_name].copy()
            geom.apply_transform(matrix)
            meshes.append(geom)
        if not meshes:
            raise ValueError(f"No geometry found in {path}")
        return trimesh.util.concatenate(meshes)
    raise ValueError(f"Unsupported mesh type loaded from {path}: {type(loaded)}")


def maybe_clean_mesh(mesh, decimate_faces: int):
    if decimate_faces <= 0:
        return mesh
    import pymeshlab
    import trimesh

    ms = pymeshlab.MeshSet()
    ms.add_mesh(pymeshlab.Mesh(vertex_matrix=mesh.vertices, face_matrix=mesh.faces))
    ms.meshing_remove_duplicate_vertices()
    ms.meshing_remove_unreferenced_vertices()
    ms.meshing_repair_non_manifold_edges()
    if len(mesh.faces) > decimate_faces:
        ms.meshing_decimation_quadric_edge_collapse_decimation(targetfacenum=decimate_faces)
    m = ms.current_mesh()
    return trimesh.Trimesh(vertices=m.vertex_matrix(), faces=m.face_matrix(), process=False)


def maybe_unwrap_xatlas(mesh):
    import numpy as np
    import trimesh
    import xatlas

    vmapping, indices, uvs = xatlas.parametrize(mesh.vertices.astype(np.float32), mesh.faces.astype(np.uint32))
    new_verts = mesh.vertices[vmapping]
    return trimesh.Trimesh(
        vertices=new_verts,
        faces=indices,
        visual=trimesh.visual.TextureVisuals(uv=uvs),
        process=False,
    )


def main() -> int:
    ap = argparse.ArgumentParser(description="Generate UE 5.9 UCX_* collision hulls (Hullyeah default, CoACD fallback)")
    ap.add_argument("--backend", choices=("hullyeah", "coacd"), default="hullyeah", help="Collision decomposition backend (default: hullyeah)")
    ap.add_argument("--input", type=Path, required=True, help="Input mesh (.glb/.obj/.ply/.stl)")
    ap.add_argument("--out", type=Path, required=True, help="Output scene path (.glb or .obj)")
    ap.add_argument("--mesh-name", type=str, help="UE mesh name for UCX_<MeshName>_XX (default: input stem)")
    ap.add_argument("--threshold", type=float, default=0.05, help="Concavity threshold (0.02 tight .. 0.12 coarse)")
    ap.add_argument("--max-hulls", type=int, default=16, help="Maximum convex hulls")
    ap.add_argument("--include-visual", action="store_true", help="Include visual mesh alongside UCX_* nodes in output")
    ap.add_argument("--decimate", type=int, default=0, help="Optional target face count for visual mesh")
    ap.add_argument("--xatlas-uv", action="store_true", help="Optional UV unwrap on visual mesh")
    ap.add_argument("--scale", type=float, default=1.0, help="Optional uniform scale factor (e.g., 100.0 for m->cm)")
    args = ap.parse_args()

    if args.backend == "hullyeah":
        return run_hullyeah_backend(args)

    import coacd
    import trimesh

    coacd.set_log_level("error")
    mesh_name = args.mesh_name or args.input.stem
    visual = load_combined_mesh(args.input)
    if abs(args.scale - 1.0) > 1e-6:
        visual.apply_scale(args.scale)

    if args.decimate > 0:
        visual = maybe_clean_mesh(visual, args.decimate)
    if args.xatlas_uv:
        visual = maybe_unwrap_xatlas(visual)

    c_mesh = coacd.Mesh(visual.vertices, visual.faces)
    parts = coacd.run_coacd(
        c_mesh,
        threshold=args.threshold,
        max_convex_hull=args.max_hulls,
    )

    scene = trimesh.Scene()
    if args.include_visual:
        scene.add_geometry(visual, node_name=mesh_name, geom_name=mesh_name)

    hull_names = []
    total_hull_tris = 0
    for idx, (verts, faces) in enumerate(parts, start=1):
        hname = f"UCX_{mesh_name}_{idx:02d}"
        hull_mesh = trimesh.Trimesh(vertices=verts, faces=faces, process=False)
        scene.add_geometry(hull_mesh, node_name=hname, geom_name=hname)
        hull_names.append(hname)
        total_hull_tris += len(faces)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    scene.export(args.out)

    bounds = visual.bounds
    dims = (bounds[1] - bounds[0]).tolist()
    print(json.dumps({
        "status": "PASS",
        "input": str(args.input),
        "output": str(args.out),
        "mesh_name": mesh_name,
        "visual_tris": int(len(visual.faces)),
        "bounds_extents": [round(float(x), 3) for x in dims],
        "ucx_hull_count": len(hull_names),
        "ucx_total_tris": int(total_hull_tris),
        "ucx_nodes": hull_names,
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
