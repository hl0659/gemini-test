"""Export camera-space FAshen1PSwingPath keys directly from and back into a UWeaponDataAsset.

Single-source-of-truth contract (AGENTS.md rule 7):
  - Reads every FAshenComboNode's AnimOverride1P, WindupTime, ActiveTime, RecoveryTime,
    bIsHeavyNode, and HeavyApexHoldSeconds directly from the on-disk UWeaponDataAsset
    (default: /Game/Data/Weapons/DA_Weapon_ArmingSword). No hand-copied node table in Python!
  - Samples weapon_r_socket & lowerarm_r on MHC_JohnAshenSpire_Body at FirstPersonArmsBaseOffsetCm=(-9, 0, -163)
    using the exact bit-for-bit mirror of AshenCharacterInternal::ComputePhaseLockedComboAnimTime.
  - Writes the sampled FAshen1PSwingPath keys back into the UWeaponDataAsset and saves it.
  - Dumps a derived human-reviewable JSON snapshot (Saved/QA/Exouch1P/DA_Weapon_ArmingSword.json)
    so reviewers can inspect binary DataAsset changes cleanly.

Usage (from repo root, via UnrealEditor-Cmd.exe):
  UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
    -Script="tools/ue5_export_1p_swing_path.py"
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

DEFAULT_WEAPON_DA = "/Game/Data/Weapons/DA_Weapon_ArmingSword"
DEFAULT_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
DEFAULT_ARMS_OFFSET = (-9.0, 0.0, -163.0)
DEFAULT_DUMP_JSON = repo_path("Saved", "QA", "Exouch1P", "DA_Weapon_ArmingSword.json")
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

PHASE_ENUM = {
    "Windup": unreal.AshenSwingPhase.WINDUP,
    "Active": unreal.AshenSwingPhase.ACTIVE,
    "Recovery": unreal.AshenSwingPhase.RECOVERY,
}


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


def _soft_path_str(obj) -> str:
    if obj is None:
        return ""
    if hasattr(obj, "get_path_name"):
        return str(obj.get_path_name())
    return str(obj)


def _dump_weapon_da_json(weapon_da, out_path: Path, sampled_meta: list[dict]) -> None:
    nodes_dump = []
    for idx, node in enumerate(weapon_da.get_editor_property("combo_nodes")):
        sp = node.get_editor_property("swing_path")
        keys = sp.get_editor_property("keys")
        nodes_dump.append({
            "index": idx,
            "node_id": str(node.get_editor_property("node_id")),
            "display_name": str(node.get_editor_property("display_name")),
            "is_heavy": bool(node.get_editor_property("is_heavy_node")),
            "swing_vector": str(node.get_editor_property("swing_vector")),
            "anim_override_1p": _soft_path_str(node.get_editor_property("anim_override1p")),
            "next_light_node_id": str(node.get_editor_property("next_light_node_id")),
            "next_heavy_node_id": str(node.get_editor_property("next_heavy_node_id")),
            "windup_s": round(float(node.get_editor_property("windup_time")), 4),
            "active_s": round(float(node.get_editor_property("active_time")), 4),
            "recovery_s": round(float(node.get_editor_property("recovery_time")), 4),
            "heavy_apex_hold_s": round(float(node.get_editor_property("heavy_apex_hold_seconds")), 4),
            "base_damage": round(float(node.get_editor_property("base_damage")), 2),
            "posture_damage": round(float(node.get_editor_property("posture_damage")), 2),
            "max_cleave_targets": int(node.get_editor_property("max_cleave_targets")),
            "armor_pierce_ratio": round(float(node.get_editor_property("armor_pierce_ratio")), 3),
            "breaks_guard": bool(node.get_editor_property("breaks_guard")),
            "trail_width_scale": round(float(node.get_editor_property("trail_width_scale")), 3),
            "swing_sfx_lead_s": round(float(node.get_editor_property("swing_sfx_lead_seconds")), 4),
            "swing_path_enabled": bool(sp.get_editor_property("enabled")),
            "swing_path_key_count": len(keys),
        })

    dump = {
        "asset_path": weapon_da.get_path_name(),
        "weapon_display_name": str(weapon_da.get_editor_property("weapon_display_name")),
        "weapon_mesh": _soft_path_str(weapon_da.get_editor_property("weapon_mesh")),
        "blade_length_cm": round(float(weapon_da.get_editor_property("blade_length_cm")), 2),
        "default_light_node_id": str(weapon_da.get_editor_property("default_light_node_id")),
        "default_heavy_node_id": str(weapon_da.get_editor_property("default_heavy_node_id")),
        "push_node_id": str(weapon_da.get_editor_property("push_node_id")),
        "push_attack_node_id": str(weapon_da.get_editor_property("push_attack_node_id")),
        "sfx": {
            slot: _soft_path_str(weapon_da.get_editor_property(slot))
            for slot in (
                "sfx_swing_light", "sfx_swing_heavy", "sfx_hit_flesh", "sfx_hit_armor",
                "sfx_parry_ring", "sfx_block_thud", "sfx_push", "sfx_posture_break",
                "sfx_weapon_inspect", "sfx_idle_fidget",
            )
        },
        "vfx": {
            slot: _soft_path_str(weapon_da.get_editor_property(slot))
            for slot in ("vfx_sparks_metal", "vfx_sparks_parry", "vfx_blood_hit", "vfx_guard_break")
        },
        "combo_nodes": nodes_dump,
        "sampled_swing_paths": sampled_meta,
    }
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(dump, indent=2) + "\n", encoding="utf-8")


def main() -> None:
    weapon_path = os.environ.get("ASHEN_WEAPON_DA", DEFAULT_WEAPON_DA)
    mesh_path = os.environ.get("ASHEN_SWING_MESH", DEFAULT_MESH)
    off_x, off_y, off_z = _parse_floats(os.environ.get("ASHEN_SWING_ARMS_OFF"), 3, DEFAULT_ARMS_OFFSET)
    dump_path = Path(os.environ.get("ASHEN_SWING_OUT_JSON", str(DEFAULT_DUMP_JSON)))
    write_back = os.environ.get("ASHEN_SWING_WRITE_DA", "1") != "0"

    weapon_da = _load_asset_required(weapon_path, "WeaponDataAsset")
    if not isinstance(weapon_da, unreal.WeaponDataAsset):
        raise RuntimeError(f"Asset is not UWeaponDataAsset: {weapon_path}")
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
            raise RuntimeError(f"Missing required socket '{SOCKET_NAME}' on {mesh_path}")
        if not skel_comp.does_socket_exist(ELBOW_BONE):
            raise RuntimeError(f"Missing required bone '{ELBOW_BONE}' on {mesh_path}")

        mesh_skel = skel_mesh.skeleton
        builder = unreal.AshenPillar2AssetBuilder
        nodes = list(weapon_da.get_editor_property("combo_nodes"))
        if not nodes:
            raise RuntimeError(f"WeaponDataAsset has zero ComboNodes: {weapon_path}")

        sampled_meta = []
        updated_nodes = []

        for node in nodes:
            node_id = str(node.get_editor_property("node_id"))
            anim_seq = node.get_editor_property("anim_override1p")
            if anim_seq is None:
                raise RuntimeError(f"ComboNode '{node_id}' on {weapon_path} has no AnimOverride1P set")
            if not isinstance(anim_seq, unreal.AnimSequence):
                anim_seq = unreal.load_asset(str(anim_seq))
            if not isinstance(anim_seq, unreal.AnimSequence):
                raise RuntimeError(f"ComboNode '{node_id}' AnimOverride1P failed to load")

            play_len = float(anim_seq.get_play_length())
            if play_len <= 1e-4:
                raise RuntimeError(f"AnimSequence has invalid play length {play_len} for {node_id}")
            anim_skel = anim_seq.get_skeleton()
            if mesh_skel is None or anim_skel is None or mesh_skel != anim_skel:
                raise RuntimeError(f"Skeleton mismatch for {node_id}: mesh={mesh_skel} anim={anim_skel}")

            w = float(node.get_editor_property("windup_time"))
            a = float(node.get_editor_property("active_time"))
            r = float(node.get_editor_property("recovery_time"))
            is_heavy = bool(node.get_editor_property("is_heavy_node"))
            hold_sec = float(node.get_editor_property("heavy_apex_hold_seconds"))

            ue_keys = []
            json_keys = []
            for phase_name, alpha in SAMPLE_SCHEDULE:
                t = max(0.0, min(play_len, _phase_anim_time(phase_name, alpha, w, a, r, play_len, is_heavy=is_heavy, hold_sec=hold_sec)))
                builder.pose_skeletal_mesh_at_time(skel_comp, anim_seq, t)

                sock_tf = skel_comp.get_socket_transform(SOCKET_NAME, unreal.RelativeTransformSpace.RTS_WORLD)
                hand = sock_tf.translation
                rot_quat = sock_tf.rotation
                blade_up = rot_quat.get_axis_z()
                blade_edge = rot_quat.get_axis_x()
                elbow = skel_comp.get_socket_transform(ELBOW_BONE, unreal.RelativeTransformSpace.RTS_WORLD).translation

                k = unreal.Ashen1PSwingKey()
                k.set_editor_property("phase", PHASE_ENUM[phase_name])
                k.set_editor_property("alpha", float(alpha))
                k.set_editor_property("hand_cam", unreal.Vector(float(hand.x), float(hand.y), float(hand.z)))
                k.set_editor_property("elbow_pole_cam", unreal.Vector(float(elbow.x), float(elbow.y), float(elbow.z)))
                k.set_editor_property("blade_up_cam", unreal.Vector(float(blade_up.x), float(blade_up.y), float(blade_up.z)))
                k.set_editor_property("blade_edge_cam", unreal.Vector(float(blade_edge.x), float(blade_edge.y), float(blade_edge.z)))
                ue_keys.append(k)

                json_keys.append({
                    "phase": phase_name,
                    "alpha": round(alpha, 3),
                    "time_s": round(t, 4),
                    "hand_cam": [round(float(hand.x), 2), round(float(hand.y), 2), round(float(hand.z), 2)],
                    "blade_up_cam": [round(float(blade_up.x), 4), round(float(blade_up.y), 4), round(float(blade_up.z), 4)],
                })

            sp = unreal.Ashen1PSwingPath()
            sp.set_editor_property("enabled", True)
            sp.set_editor_property("pos_weight", 1.0)
            sp.set_editor_property("rot_weight", 1.0)
            sp.set_editor_property("windup_ease", 1.0)
            sp.set_editor_property("active_ease", 1.0)
            sp.set_editor_property("recovery_ease", 1.0)
            sp.set_editor_property("entry_blend_alpha", 0.14)
            sp.set_editor_property("exit_blend_alpha", 0.84)
            sp.set_editor_property("keys", ue_keys)
            node.set_editor_property("swing_path", sp)
            updated_nodes.append(node)

            sampled_meta.append({
                "node_id": node_id,
                "anim": anim_seq.get_path_name(),
                "play_length_s": round(play_len, 4),
                "durations_s": [round(w, 4), round(a, 4), round(r, 4)],
                "keys": json_keys,
            })

        if write_back:
            weapon_da.set_editor_property("combo_nodes", updated_nodes)
            unreal.EditorAssetLibrary.save_loaded_asset(weapon_da, only_if_is_dirty=False)

        _dump_weapon_da_json(weapon_da, dump_path, sampled_meta)
        print(f"SWING_PATH_DA_EXPORT_OK weapon={weapon_path} nodes={len(updated_nodes)} saved={write_back} dump={dump_path}")
    finally:
        actor_sub.destroy_actor(actor)


if __name__ == "__main__":
    main()
