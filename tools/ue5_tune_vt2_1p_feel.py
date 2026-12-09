"""Declaratively tune DA_Weapon_ArmingSword 1P timings, hitstop, and CameraFeel to VT2 Kruber 1H Sword targets.

Fully idempotent: overwrites only DA_Weapon_ArmingSword combo node timing, hitstop, lunge, and
FAshenComboCameraFeel properties. Always run `tools/ue5_export_1p_swing_path.py` immediately after
so FAshen1PSwingPath stays aligned with the updated phase durations.
"""
from __future__ import annotations

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

WEAPON_DA_PATH = "/Game/Data/Weapons/DA_Weapon_ArmingSword"
REPORT_PATH = repo_path("Saved", "QA", "VT2", "p5_1p_tune_report.json")

# VT2 Kruber 1H Sword cadence + crisp non-nauseating 1P camera feel (see Saved/Reference/VT2/measurements.json)
VT2_NODE_SPECS: dict[str, dict] = {
    "L1": {
        "windup_time": 0.19,
        "active_time": 0.135,
        "recovery_time": 0.29,
        "chain_cancel_fraction": 0.42,
        "hitstop_seconds": 0.036,
        "forward_lunge_impulse": 120.0,
        "camera_feel": {
            "windup_pitch_deg": 0.65,
            "windup_roll_deg": 1.15,
            "windup_fov_delta": -0.55,
            "active_pitch_deg": -1.05,
            "active_roll_deg": -1.85,
            "active_fov_impulse": 1.25,
            "active_lunge_cm": 1.85,
            "hit_confirm_pitch_deg": -1.85,
            "hit_confirm_roll_deg": 1.25,
        },
    },
    "L2": {
        "windup_time": 0.18,
        "active_time": 0.12,
        "recovery_time": 0.23,
        "chain_cancel_fraction": 0.42,
        "hitstop_seconds": 0.036,
        "forward_lunge_impulse": 120.0,
        "camera_feel": {
            "windup_pitch_deg": 0.65,
            "windup_roll_deg": -1.15,
            "windup_fov_delta": -0.55,
            "active_pitch_deg": -1.05,
            "active_roll_deg": 1.85,
            "active_fov_impulse": 1.25,
            "active_lunge_cm": 1.85,
            "hit_confirm_pitch_deg": -1.85,
            "hit_confirm_roll_deg": 1.25,
        },
    },
    "L3": {
        "windup_time": 0.22,
        "active_time": 0.13,
        "recovery_time": 0.27,
        "chain_cancel_fraction": 0.44,
        "hitstop_seconds": 0.048,
        "forward_lunge_impulse": 140.0,
        "camera_feel": {
            "windup_pitch_deg": 2.60,
            "windup_roll_deg": 0.45,
            "windup_fov_delta": -1.45,
            "active_pitch_deg": -3.40,
            "active_roll_deg": -0.60,
            "active_fov_impulse": 2.25,
            "active_lunge_cm": 3.00,
            "hit_confirm_pitch_deg": -2.85,
            "hit_confirm_roll_deg": 1.50,
        },
    },
    "H1": {
        "windup_time": 0.33,
        "active_time": 0.15,
        "recovery_time": 0.28,
        "heavy_apex_hold_seconds": 0.24,
        "chain_cancel_fraction": 0.40,
        "hitstop_seconds": 0.052,
        "forward_lunge_impulse": 160.0,
        "camera_feel": {
            "windup_pitch_deg": 1.05,
            "windup_roll_deg": 2.05,
            "windup_fov_delta": -1.75,
            "active_pitch_deg": -1.65,
            "active_roll_deg": -2.85,
            "active_fov_impulse": 2.60,
            "active_lunge_cm": 3.20,
            "hit_confirm_pitch_deg": -2.80,
            "hit_confirm_roll_deg": 1.80,
        },
    },
    "H2": {
        "windup_time": 0.33,
        "active_time": 0.15,
        "recovery_time": 0.28,
        "heavy_apex_hold_seconds": 0.26,
        "chain_cancel_fraction": 0.40,
        "hitstop_seconds": 0.054,
        "forward_lunge_impulse": 165.0,
        "camera_feel": {
            "windup_pitch_deg": 1.05,
            "windup_roll_deg": -2.05,
            "windup_fov_delta": -1.75,
            "active_pitch_deg": -1.65,
            "active_roll_deg": 2.85,
            "active_fov_impulse": 2.60,
            "active_lunge_cm": 3.20,
            "hit_confirm_pitch_deg": -2.80,
            "hit_confirm_roll_deg": 1.80,
        },
    },
    "Push": {
        "windup_time": 0.10,
        "active_time": 0.09,
        "recovery_time": 0.18,
        "chain_cancel_fraction": 0.30,  # 0.18 * 0.30 = 54 ms Push -> PushAttack transition (VT2 target: 33-90 ms)
        "hitstop_seconds": 0.030,
        "forward_lunge_impulse": 95.0,
        "camera_feel": {
            "windup_pitch_deg": -0.80,
            "windup_roll_deg": 0.50,
            "windup_fov_delta": -1.00,
            "active_pitch_deg": -1.80,
            "active_roll_deg": 1.00,
            "active_fov_impulse": 2.00,
            "active_lunge_cm": 4.80,
            "hit_confirm_pitch_deg": -1.60,
            "hit_confirm_roll_deg": 1.00,
        },
    },
    "PushAttack": {
        "windup_time": 0.16,
        "active_time": 0.12,
        "recovery_time": 0.23,
        "chain_cancel_fraction": 0.40,
        "hitstop_seconds": 0.042,
        "forward_lunge_impulse": 145.0,
        "camera_feel": {
            "windup_pitch_deg": 0.85,
            "windup_roll_deg": 1.40,
            "windup_fov_delta": -0.90,
            "active_pitch_deg": -1.45,
            "active_roll_deg": -2.00,
            "active_fov_impulse": 1.80,
            "active_lunge_cm": 3.20,
            "hit_confirm_pitch_deg": -2.20,
            "hit_confirm_roll_deg": 1.40,
        },
    },
}


def main() -> None:
    eal = unreal.EditorAssetLibrary
    da = eal.load_asset(WEAPON_DA_PATH)
    if da is None:
        raise RuntimeError(f"Missing {WEAPON_DA_PATH}")

    nodes = list(da.get_editor_property("combo_nodes"))
    if not nodes:
        raise RuntimeError(f"No ComboNodes on {WEAPON_DA_PATH}")

    seen = set()
    updated_nodes = []
    node_summary = []
    for node in nodes:
        nid = str(node.get_editor_property("node_id"))
        if nid in VT2_NODE_SPECS:
            seen.add(nid)
            spec = VT2_NODE_SPECS[nid]
            for field in (
                "windup_time", "active_time", "recovery_time",
                "heavy_apex_hold_seconds", "chain_cancel_fraction",
                "hitstop_seconds", "forward_lunge_impulse",
            ):
                if field in spec:
                    node.set_editor_property(field, float(spec[field]))
            cf = node.get_editor_property("camera_feel")
            for k, v in spec["camera_feel"].items():
                cf.set_editor_property(k, float(v))
            node.set_editor_property("camera_feel", cf)
            node_summary.append({
                "node_id": nid,
                "W_ms": round(spec["windup_time"] * 1000.0, 1),
                "A_ms": round(spec["active_time"] * 1000.0, 1),
                "R_ms": round(spec["recovery_time"] * 1000.0, 1),
                "chain_ms": round(spec["recovery_time"] * spec["chain_cancel_fraction"] * 1000.0, 1),
                "hitstop_ms": round(spec["hitstop_seconds"] * 1000.0, 1),
            })
        updated_nodes.append(node)

    missing = set(VT2_NODE_SPECS.keys()) - seen
    if missing:
        raise RuntimeError(f"Missing expected ComboNodes on {WEAPON_DA_PATH}: {sorted(missing)}")

    da.set_editor_property("combo_nodes", updated_nodes)
    if not eal.save_loaded_asset(da, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving {WEAPON_DA_PATH}")

    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps({"nodes": node_summary}, indent=2) + "\n", encoding="utf-8")
    unreal.log("P5_1P_TUNE_OK")


if __name__ == "__main__":
    main()
