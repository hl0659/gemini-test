"""Export camera-space FAshen1PSwingPath keys from authored/retargeted 1P AnimSequences.

Runs inside UnrealEditor-Cmd.exe via -Run=PythonScript so the T2 server-safe
hit-sweep (CombatComponent::ComputeActiveSweepSegmentWorld) tracks the exact
weapon_r_socket trajectory of the rendered Split-Rig FirstPersonArmsMesh.

Mirrors AshenCharacterInternal::ComputePhaseLockedComboAnimTime bit-for-bit,
including Heavy Windup apex hold -> Active [HoldSec, ActiveEnd] remapping so
both Light and Heavy nodes stay locked to the visible 1P blade with zero pop.

Usage (from repo root, via UnrealEditor-Cmd.exe):
  Single node (default L1):
    UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
      -Script="tools/ue5_export_1p_swing_path.py"

  Batch export all 8 Arming Sword combo nodes into JSON + C++ lines:
    set ASHEN_SWING_BATCH=1
    set ASHEN_SWING_OUT_JSON=Saved/QA/Exouch1P/arming_sword_swing_paths.json
    UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
      -Script="tools/ue5_export_1p_swing_path.py"
"""

from __future__ import annotations

import json
import os
from pathlib import Path

import unreal


DEFAULT_ANIM = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L1_SlashRL"
DEFAULT_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
DEFAULT_DURATIONS = (0.21, 0.14, 0.31)
DEFAULT_ARMS_OFFSET = (-9.0, 0.0, -163.0)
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

# Canonical Arming Sword combo node definitions matching WeaponDataAsset.cpp
ARMING_SWORD_NODES = [
    ("L1",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L1_SlashRL",       (0.21, 0.14, 0.31), False, 0.30),
    ("L2",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L2_SlashLR",       (0.20, 0.16, 0.24), False, 0.30),
    ("L3",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L3_SweepRL",       (0.23, 0.18, 0.28), False, 0.30),
    ("H1",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H1_HeavySweepRL",  (0.30, 0.20, 0.32), True,  0.30),
    ("H2",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H2_HeavyStab",     (0.28, 0.18, 0.30), True,  0.28),
    ("H3",         "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H3_HeavySweepLR",  (0.32, 0.20, 0.34), True,  0.30),
    ("Push",       "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_Push",             (0.17, 0.14, 0.30), False, 0.30),
    ("PushAttack", "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_PushAttack_Stab",  (0.25, 0.18, 0.32), False, 0.30),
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


def _phase_anim_time(
    phase: str,
    alpha: float,
    w: float,
    a: float,
    r: float,
    play_len: float,
    is_heavy: bool = False,
    hold_sec: float = 0.30,
) -> float:
    """Exact mirror of AshenCharacterInternal::ComputePhaseLockedComboAnimTime."""
    safe_len = max(0.01, float(play_len))
    total = max(0.05, float(w) + float(a) + float(r))
    clamped_a = max(0.0, min(1.0, float(alpha)))
    raw_windup_end = (w / total) * safe_len
    windup_end = min(raw_windup_end, max(0.0, min(safe_len, hold_sec))) if is_heavy else raw_windup_end
    active_end = max(windup_end, ((w + a) / total) * safe_len)

    if phase == "Windup":
        raw_t = clamped_a * raw_windup_end
        return min(raw_t, windup_end) if is_heavy else raw_t
    if phase == "Active":
        return windup_end + (active_end - windup_end) * clamped_a
    if phase == "Recovery":
        return active_end + (safe_len - active_end) * clamped_a
    raise RuntimeError(f"Unknown phase: {phase}")


def _export_node(
    skel_comp,
    skel_mesh,
    node_id: str,
    anim_path: str,
    durations: tuple[float, float, float],
    is_heavy: bool,
    hold_sec: float,
) -> dict:
    anim_seq = _load_asset_required(anim_path, "AnimSequence")
    play_len = float(anim_seq.get_play_length())
    if play_len <= 1e-4:
        raise RuntimeError(f"AnimSequence has invalid play length {play_len}: {anim_path}")

    mesh_skel = skel_mesh.skeleton
    anim_skel = anim_seq.get_skeleton()
    if mesh_skel is None or anim_skel is None or mesh_skel != anim_skel:
        raise RuntimeError(f"Skeleton mismatch between mesh ({mesh_skel}) and anim ({anim_skel}) for {node_id}")

    w, a, r = durations
    builder = unreal.AshenPillar2AssetBuilder
    keys = []
    for phase, alpha in SAMPLE_SCHEDULE:
        t = _phase_anim_time(phase, alpha, w, a, r, play_len, is_heavy=is_heavy, hold_sec=hold_sec)
        t = max(0.0, min(play_len, t))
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

    cpp_lines = []
    for k in keys:
        hc = k["hand_cam"]
        ep = k["elbow_pole_cam"]
        bu = k["blade_up_cam"]
        be = k["blade_edge_cam"]
        phase_tok = f'{k["phase"]},'
        cpp_lines.append(
            f'AddSwingKey(N, EAshenSwingPhase::{phase_tok:<9s} {k["alpha"]:4.2f}f, '
            f'FVector({hc[0]:6.2f}f, {hc[1]:6.2f}f, {hc[2]:6.2f}f), '
            f'FVector({ep[0]:6.2f}f, {ep[1]:6.2f}f, {ep[2]:6.2f}f), '
            f'FVector({bu[0]:7.4f}f, {bu[1]:7.4f}f, {bu[2]:7.4f}f), '
            f'FVector({be[0]:7.4f}f, {be[1]:7.4f}f, {be[2]:7.4f}f)); // t={k["time_s"]:.4f}s'
        )

    return {
        "node_id": node_id,
        "anim": anim_path,
        "play_length_s": round(play_len, 4),
        "durations_s": [w, a, r],
        "is_heavy": is_heavy,
        "heavy_apex_hold_s": hold_sec if is_heavy else 0.0,
        "keys": keys,
        "cpp_lines": cpp_lines,
    }


def main() -> None:
    mesh_path = os.environ.get("ASHEN_SWING_MESH", DEFAULT_MESH)
    off_x, off_y, off_z = _parse_floats(
        os.environ.get("ASHEN_SWING_ARMS_OFF"), 3, DEFAULT_ARMS_OFFSET
    )
    batch_mode = os.environ.get("ASHEN_SWING_BATCH", "0") == "1"
    out_json = os.environ.get("ASHEN_SWING_OUT_JSON", "")

    skel_mesh = _load_asset_required(mesh_path, "SkeletalMesh")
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

        if batch_mode:
            nodes_out = []
            for node_id, anim_path, durs, is_heavy, hold_sec in ARMING_SWORD_NODES:
                nodes_out.append(_export_node(skel_comp, skel_mesh, node_id, anim_path, durs, is_heavy, hold_sec))
            payload = {
                "mesh": mesh_path,
                "arms_offset_cm": [off_x, off_y, off_z],
                "nodes": nodes_out,
            }
            print("ASHEN_SWING_BATCH_BEGIN", flush=True)
            for nd in nodes_out:
                print(f"// === {nd['node_id']} ({nd['anim']}, len={nd['play_length_s']}s) ===", flush=True)
                for line in nd["cpp_lines"]:
                    print(line, flush=True)
            print("ASHEN_SWING_BATCH_END", flush=True)
        else:
            anim_path = os.environ.get("ASHEN_SWING_ANIM", DEFAULT_ANIM)
            durs = _parse_floats(os.environ.get("ASHEN_SWING_DURATIONS"), 3, DEFAULT_DURATIONS)
            is_heavy = os.environ.get("ASHEN_SWING_HEAVY", "0") == "1"
            hold_sec = float(os.environ.get("ASHEN_SWING_HOLD_SEC", "0.30"))
            nd = _export_node(skel_comp, skel_mesh, "Single", anim_path, durs, is_heavy, hold_sec)
            payload = {
                "anim": anim_path,
                "mesh": mesh_path,
                "play_length_s": nd["play_length_s"],
                "durations_s": nd["durations_s"],
                "arms_offset_cm": [off_x, off_y, off_z],
                "keys": nd["keys"],
                "cpp_lines": nd["cpp_lines"],
            }
            print("ASHEN_SWING_EXPORT_BEGIN", flush=True)
            for line in nd["cpp_lines"]:
                print(line, flush=True)
            print("ASHEN_SWING_EXPORT_END", flush=True)
    finally:
        actor_sub.destroy_actor(actor)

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
