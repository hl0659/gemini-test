#!/usr/bin/env python3
"""
Ashen Spire — Automatic CoACD UCX Convex Collision & Mesh Prep CLI
------------------------------------------------------------------
Generates watertight, concavity-preserving UE 5.8 `UCX_<Name>_01..NN` collision
hulls from any static mesh (.glb/.obj/.ply/.stl) in <1s using SIGGRAPH CoACD +
trimesh, with optional pymeshlab cleanup/decimation and xatlas UV unwrapping.

Usage:
  tools/pipeline/.venv/Scripts/python.exe tools/pipeline/make_ucx.py \
      --input ArtSource/Exports/SM_Gothic_GateArch_01.glb \
      --out ArtSource/Exports/SM_Gothic_GateArch_01_ucx.glb \
      --mesh-name SM_Gothic_GateArch_01 \
      --threshold 0.05 \
      --max-hulls 16
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import coacd
import numpy as np
import trimesh


def load_combined_mesh(path: Path) -> trimesh.Trimesh:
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


def maybe_clean_mesh(mesh: trimesh.Trimesh, decimate_faces: int) -> trimesh.Trimesh:
    if decimate_faces <= 0:
        return mesh
    import pymeshlab

    ms = pymeshlab.MeshSet()
    ms.add_mesh(pymeshlab.Mesh(vertex_matrix=mesh.vertices, face_matrix=mesh.faces))
    ms.meshing_remove_duplicate_vertices()
    ms.meshing_remove_unreferenced_vertices()
    ms.meshing_repair_non_manifold_edges()
    if len(mesh.faces) > decimate_faces:
        ms.meshing_decimation_quadric_edge_collapse_decimation(targetfacenum=decimate_faces)
    m = ms.current_mesh()
    return trimesh.Trimesh(vertices=m.vertex_matrix(), faces=m.face_matrix(), process=False)


def maybe_unwrap_xatlas(mesh: trimesh.Trimesh) -> trimesh.Trimesh:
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
    ap = argparse.ArgumentParser(description="Generate UE 5.8 UCX_* collision hulls via CoACD")
    ap.add_argument("--input", type=Path, required=True, help="Input mesh (.glb/.obj/.ply/.stl)")
    ap.add_argument("--out", type=Path, required=True, help="Output scene path (.glb or .obj)")
    ap.add_argument("--mesh-name", type=str, help="UE mesh name for UCX_<MeshName>_XX (default: input stem)")
    ap.add_argument("--threshold", type=float, default=0.05, help="CoACD concavity threshold (0.02 tight .. 0.12 coarse)")
    ap.add_argument("--max-hulls", type=int, default=16, help="Maximum convex hulls")
    ap.add_argument("--include-visual", action="store_true", help="Include visual mesh alongside UCX_* nodes in output")
    ap.add_argument("--decimate", type=int, default=0, help="Optional pymeshlab target face count for visual mesh")
    ap.add_argument("--xatlas-uv", action="store_true", help="Optional xatlas UV unwrap on visual mesh")
    ap.add_argument("--scale", type=float, default=1.0, help="Optional uniform scale factor (e.g., 100.0 for m->cm)")
    args = ap.parse_args()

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
