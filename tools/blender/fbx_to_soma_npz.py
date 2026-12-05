#!/usr/bin/env python3
"""
Ashen Spire — UE4/Mannequin Optical Mocap FBX -> Canonical Ashen-Coord SOMA .npz
================================================================================
Extracts world-space 4x4 bone transforms & rest bind transforms from any standard
UE4/UE5 Mannequin optical mocap FBX (e.g., MoCap Online, UE Game Animation Sample,
Rokoko) into the exact canonical Ashen-coord `.npz` schema consumed by
`tools/blender/retarget_soma_to_knight.py`.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix

# Map canonical SOMA names expected by retarget_soma_to_knight.py -> UE4 Mannequin bone names
SOMA_TO_UE4 = [
    ("Hips",          "pelvis"),
    ("Spine1",        "spine_01"),
    ("Spine2",        "spine_02"),
    ("Chest",         "spine_03"),
    ("Neck1",         "neck_01"),
    ("Head",          "head"),
    ("LeftShoulder",  "clavicle_l"),
    ("LeftArm",       "upperarm_l"),
    ("LeftForeArm",   "lowerarm_l"),
    ("LeftHand",      "hand_l"),
    ("RightShoulder", "clavicle_r"),
    ("RightArm",      "upperarm_r"),
    ("RightForeArm",  "lowerarm_r"),
    ("RightHand",     "hand_r"),
    ("LeftLeg",       "thigh_l"),
    ("LeftShin",      "calf_l"),
    ("LeftFoot",      "foot_l"),
    ("LeftToeBase",   "ball_l"),
    ("RightLeg",      "thigh_r"),
    ("RightShin",     "calf_r"),
    ("RightFoot",     "foot_r"),
    ("RightToeBase",  "ball_r"),
]


def mat4_to_np(m: Matrix) -> np.ndarray:
    return np.array(
        [[m[r][c] for c in range(4)] for r in range(4)],
        dtype=np.float32,
    )


def convert_fbx(fbx_path: Path, npz_path: Path) -> dict:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    if arm is None:
        raise RuntimeError(f"No armature in {fbx_path}")

    fps = float(bpy.context.scene.render.fps)
    if arm.animation_data and arm.animation_data.action:
        f0 = int(round(arm.animation_data.action.frame_range[0]))
        f1 = int(round(arm.animation_data.action.frame_range[1]))
    else:
        f0, f1 = bpy.context.scene.frame_start, bpy.context.scene.frame_end

    # Rest world matrices (in meters! arm.matrix_world includes 0.01 scale from cm FBX)
    # Build orthonormal 4x4 rest matrices (no scale embedded in upper-left 3x3!)
    arm_world = arm.matrix_world.copy()
    arm_scale = arm_world.to_scale()
    arm_rot_mat = arm_world.to_3x3().normalized()

    names = [s for s, _ in SOMA_TO_UE4]
    J = len(names)
    bind_world = np.zeros((J, 4, 4), dtype=np.float32)
    for j, (s_name, u_name) in enumerate(SOMA_TO_UE4):
        b = arm.data.bones[u_name]
        pos_w = arm_world @ b.head_local
        rot_w = (arm_rot_mat @ b.matrix_local.to_3x3()).normalized()
        m = rot_w.to_4x4()
        m.translation = pos_w
        bind_world[j] = mat4_to_np(m)

    # Evaluate animated world transforms frame by frame
    T = max(2, f1 - f0 + 1)
    world_mats = np.zeros((T, J, 4, 4), dtype=np.float32)
    for idx, f in enumerate(range(f0, f1 + 1)):
        bpy.context.scene.frame_set(f)
        dg = bpy.context.evaluated_depsgraph_get()
        arm_eval = arm.evaluated_get(dg)
        aw = arm_eval.matrix_world
        aw_rot = aw.to_3x3().normalized()
        for j, (s_name, u_name) in enumerate(SOMA_TO_UE4):
            pb = arm_eval.pose.bones[u_name]
            pos_w = aw @ pb.matrix.to_translation()
            rot_w = (aw_rot @ pb.matrix.to_3x3()).normalized()
            m = rot_w.to_4x4()
            m.translation = pos_w
            world_mats[idx, j] = mat4_to_np(m)

    # Ground bind_world so lowest foot/toe is Z=0
    min_bind_z = float(bind_world[:, 2, 3].min())
    bind_world[:, 2, 3] -= min_bind_z

    # Ensure canonical Ashen facing (Right=+X, Fwd=+Y, Up=+Z): if RightArm.x < LeftArm.x, rotate 180 deg around Z
    idx_la = names.index("LeftArm")
    idx_ra = names.index("RightArm")
    if bind_world[idx_ra, 0, 3] < bind_world[idx_la, 0, 3]:
        Rz180 = np.diag([-1.0, -1.0, 1.0, 1.0]).astype(np.float32)
        bind_world = np.einsum("ab,jbc->jac", Rz180, bind_world)
        world_mats = np.einsum("ab,tjbc->tjac", Rz180, world_mats)

    contacts = np.zeros((T, 6), dtype=np.float32)
    npz_path.parent.mkdir(parents=True, exist_ok=True)
    np.savez_compressed(
        str(npz_path),
        fps=np.array(fps, dtype=np.float32),
        joint_names=np.array(names, dtype=object),
        parents=np.array([-1] * J, dtype=np.int32),
        bind_world=bind_world,
        world_mats=world_mats,
        foot_contacts=contacts,
    )
    info = {
        "fbx": fbx_path.name,
        "npz": str(npz_path),
        "frames": int(T),
        "fps": fps,
        "duration_s": round((T - 1) / max(1.0, fps), 2),
        "hips_z_m": [round(float(world_mats[:, 0, 2, 3].min()), 3), round(float(world_mats[:, 0, 2, 3].max()), 3)],
    }
    print(f"[FBX->NPZ] {json.dumps(info)}", flush=True)
    return info


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest", type=Path, required=True)
    args = ap.parse_args(argv)
    jobs = json.loads(args.manifest.read_text(encoding="utf-8"))
    for j in jobs:
        convert_fbx(Path(j["fbx"]), Path(j["npz"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
