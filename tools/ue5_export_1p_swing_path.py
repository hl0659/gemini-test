"""Export camera-space FAshen1PSwingPath keys from any authored 1P AnimSequence.

Runs inside UnrealEditor-Cmd.exe via -Run=PythonScript so the T2 server-safe
hit-sweep (CombatComponent::ComputeActiveSweepSegmentWorld) tracks the exact
weapon_r_socket trajectory of the rendered Split-Rig FirstPersonArmsMesh.

Usage (from repo root, via UnrealEditor-Cmd.exe):
  UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
    -Script="tools/ue5_export_1p_swing_path.py"

Optional env vars (avoids Unreal CLI flag stripping):
  ASHEN_SWING_ANIM       UE package path (default: /Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_LightSlash_L1)
  ASHEN_SWING_MESH       UE skeletal mesh path (default: /Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body)
  ASHEN_SWING_DURATIONS  Comma-separated Windup,Active,Recovery seconds (default: 0.21,0.16,0.24)
  ASHEN_SWING_ARMS_OFF   Comma-separated X,Y,Z cm offset from camera (default: -17.0,0.0,-178.0)
  ASHEN_SWING_OUT_JSON   Optional relative/absolute output JSON path
"""

from __future__ import annotations

import json
import os
from pathlib import Path

import unreal


DEFAULT_ANIM = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_LightSlash_L1"
DEFAULT_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
DEFAULT_DURATIONS = (0.21, 0.16, 0.24)
DEFAULT_ARMS_OFFSET = (-17.0, 0.0, -178.0)
SOCKET_NAME = "weapon_r_socket"
ELBOW_BONE = "lowerarm_r"

SAMPLE_SCHEDULE = [
    ("Windup", 0.00),
    ("Windup", 0.50),
    ("Windup", 1.00),
    ("Active", 0.25),
    ("Active", 0.50),
    ("Active", 0.75),
    ("Active", 1.00),
    ("Recovery", 0.50),
    ("Recovery", 1.00),
]


def _parse_floats(raw: str | None, expected: int, fallback: tuple[float, ...]) -> tuple[float, ...]:
    if not raw:
        return fallback
    parts = [float(p.strip()) for p in raw.split(",") if p.strip()]
    if len(parts) != expected:
        raise RuntimeError(f"Expected {expected} comma-separated floats, got {raw!r}")
    return tuple(parts)


def _load_asset_required(pkg_path: str, label: str):
    asset = unreal.EditorAssetLibrary.load_asset(pkg_path)
    if asset is None:
        raise RuntimeError(f"Missing required {label}: {pkg_path}")
    return asset


def _phase_fraction(phase: str, alpha: float, w: float, a: float, r: float) -> float:
    total = w + a + r
    if total <= 1e-6:
        raise RuntimeError(f"Non-positive total duration ({w}, {a}, {r})")
    if phase == "Windup":
        return (alpha * w) / total
    if phase == "Active":
        return (w + alpha * a) / total
    if phase == "Recovery":
        return (w + a + alpha * r) / total
    raise RuntimeError(f"Unknown phase: {phase}")


def main() -> None:
    anim_path = os.environ.get("ASHEN_SWING_ANIM", DEFAULT_ANIM)
    mesh_path = os.environ.get("ASHEN_SWING_MESH", DEFAULT_MESH)
    windup_s, active_s, recovery_s = _parse_floats(
        os.environ.get("ASHEN_SWING_DURATIONS"), 3, DEFAULT_DURATIONS
    )
    off_x, off_y, off_z = _parse_floats(
        os.environ.get("ASHEN_SWING_ARMS_OFF"), 3, DEFAULT_ARMS_OFFSET
    )
    out_json = os.environ.get("ASHEN_SWING_OUT_JSON", "")

    skel_mesh = _load_asset_required(mesh_path, "SkeletalMesh")
    anim_seq = _load_asset_required(anim_path, "AnimSequence")
    play_len = float(anim_seq.get_play_length())
    if play_len <= 1e-4:
        raise RuntimeError(f"AnimSequence has invalid play length {play_len}: {anim_path}")

    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if editor_sub is None or editor_sub.get_editor_world() is None:
        raise RuntimeError("No editor world available to spawn transient sampling actor")

    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor,
        unreal.Vector(off_x, off_y, off_z),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0),
    )
    if actor is None:
        raise RuntimeError("Failed to spawn transient SkeletalMeshActor")

    try:
        skel_comp = actor.skeletal_mesh_component
        skel_comp.set_skeletal_mesh_asset(skel_mesh)
        skel_comp.set_world_location_and_rotation(
            unreal.Vector(off_x, off_y, off_z),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0),
            False,
            True,
        )
        if not skel_comp.does_socket_exist(SOCKET_NAME):
            raise RuntimeError(f"Mesh {mesh_path} is missing required socket '{SOCKET_NAME}'")
        if skel_comp.get_bone_index(ELBOW_BONE) < 0:
            raise RuntimeError(f"Mesh {mesh_path} is missing required bone '{ELBOW_BONE}'")
        mesh_skel = skel_mesh.skeleton
        anim_skel = anim_seq.get_skeleton()
        if mesh_skel is None or anim_skel is None or mesh_skel != anim_skel:
            raise RuntimeError(
                f"Skeleton mismatch between mesh ({mesh_skel}) and anim ({anim_skel})"
            )

        builder = unreal.AshenPillar2AssetBuilder
        keys = []
        for phase, alpha in SAMPLE_SCHEDULE:
            u = _phase_fraction(phase, alpha, windup_s, active_s, recovery_s)
            t = max(0.0, min(play_len, u * play_len))
            builder.pose_skeletal_mesh_at_time(skel_comp, anim_seq, t)

            sock_tf = skel_comp.get_socket_transform(SOCKET_NAME, unreal.RelativeTransformSpace.RTS_WORLD)
            hand = sock_tf.translation
            rot_quat = sock_tf.rotation
            blade_up = rot_quat.get_axis_z()
            blade_edge = rot_quat.get_axis_x()

            elbow_tf = skel_comp.get_socket_transform(ELBOW_BONE, unreal.RelativeTransformSpace.RTS_WORLD)
            elbow = elbow_tf.translation

            keys.append(
                {
                    "phase": phase,
                    "alpha": round(alpha, 3),
                    "time_s": round(t, 4),
                    "hand_cam": [round(float(hand.x), 2), round(float(hand.y), 2), round(float(hand.z), 2)],
                    "elbow_pole_cam": [round(float(elbow.x), 2), round(float(elbow.y), 2), round(float(elbow.z), 2)],
                    "blade_up_cam": [round(float(blade_up.x), 4), round(float(blade_up.y), 4), round(float(blade_up.z), 4)],
                    "blade_edge_cam": [round(float(blade_edge.x), 4), round(float(blade_edge.y), 4), round(float(blade_edge.z), 4)],
                }
            )
    finally:
        actor_sub.destroy_actor(actor)

    cpp_lines = []
    for k in keys:
        hc = k["hand_cam"]
        ep = k["elbow_pole_cam"]
        bu = k["blade_up_cam"]
        be = k["blade_edge_cam"]
        phase_tok = f'{k["phase"]},'
        cpp_lines.append(
            f'AddL1Key(EAshenSwingPhase::{phase_tok:<9s} {k["alpha"]:4.2f}f, '
            f'FVector({hc[0]:6.2f}f, {hc[1]:6.2f}f, {hc[2]:6.2f}f), '
            f'FVector({ep[0]:6.2f}f, {ep[1]:6.2f}f, {ep[2]:6.2f}f), '
            f'FVector({bu[0]:7.4f}f, {bu[1]:7.4f}f, {bu[2]:7.4f}f), '
            f'FVector({be[0]:7.4f}f, {be[1]:7.4f}f, {be[2]:7.4f}f)); // t={k["time_s"]:.4f}s'
        )

    payload = {
        "anim": anim_path,
        "mesh": mesh_path,
        "play_length_s": round(play_len, 4),
        "durations_s": [windup_s, active_s, recovery_s],
        "arms_offset_cm": [off_x, off_y, off_z],
        "keys": keys,
        "cpp_lines": cpp_lines,
    }

    print("ASHEN_SWING_EXPORT_BEGIN", flush=True)
    for line in cpp_lines:
        print(line, flush=True)
    print("ASHEN_SWING_EXPORT_END", flush=True)

    if out_json:
        out_path = Path(out_json)
        if not out_path.is_absolute():
            repo_root = Path(unreal.Paths.project_dir()).resolve()
            out_path = repo_root / out_path
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
        print(f"ASHEN_SWING_EXPORT_JSON={out_path}", flush=True)


if __name__ == "__main__":
    main()
