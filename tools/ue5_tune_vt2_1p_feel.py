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
            "arms1p_framing_offset_cm": (0.0, 0.0, 0.0),
            "hold_arms1p_framing_through_active": False,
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
            "arms1p_framing_offset_cm": (-12.0, 6.5, -18.0),
            "hold_arms1p_framing_through_active": False,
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
            "arms1p_framing_offset_cm": (0.0, 0.0, 0.0),
            "hold_arms1p_framing_through_active": False,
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
            "arms1p_framing_offset_cm": (-4.5, -4.5, 2.5),
            "hold_arms1p_framing_through_active": True,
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
            "arms1p_framing_offset_cm": (-7.5, 1.0, -6.5),
            "hold_arms1p_framing_through_active": False,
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
            "arms1p_framing_offset_cm": (0.0, 0.0, 0.0),
            "hold_arms1p_framing_through_active": False,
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
            "arms1p_framing_offset_cm": (-12.0, 6.5, -18.0),
            "hold_arms1p_framing_through_active": False,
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
                if k == "arms1p_framing_offset_cm":
                    cf.set_editor_property(k, unreal.Vector(float(v[0]), float(v[1]), float(v[2])))
                elif k == "hold_arms1p_framing_through_active":
                    cf.set_editor_property(k, bool(v))
                else:
                    cf.set_editor_property(k, float(v))
            node.set_editor_property("camera_feel", cf)
        updated_nodes.append(node)

    missing = set(VT2_NODE_SPECS.keys()) - seen
    if missing:
        raise RuntimeError(f"Missing expected ComboNodes on {WEAPON_DA_PATH}: {sorted(missing)}")

    da.set_editor_property("combo_nodes", updated_nodes)
    if not eal.save_loaded_asset(da, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving {WEAPON_DA_PATH}")

    # Re-sync FAshen1PSwingPath automatically so live sweep alignment is never a forgotten manual step.
    import ue5_export_1p_swing_path
    ue5_export_1p_swing_path.main()

    # Fail-closed read-back verification directly from the saved on-disk UWeaponDataAsset (Honesty Rule 4).
    reloaded = eal.load_asset(WEAPON_DA_PATH)
    if reloaded is None:
        raise RuntimeError(f"Failed reloading {WEAPON_DA_PATH} after save")
    verified_nodes = []
    for node in reloaded.get_editor_property("combo_nodes"):
        nid = str(node.get_editor_property("node_id"))
        if nid not in VT2_NODE_SPECS:
            continue
        spec = VT2_NODE_SPECS[nid]
        w = float(node.get_editor_property("windup_time"))
        a = float(node.get_editor_property("active_time"))
        r = float(node.get_editor_property("recovery_time"))
        c = float(node.get_editor_property("chain_cancel_fraction"))
        h = float(node.get_editor_property("hitstop_seconds"))
        cf = node.get_editor_property("camera_feel")
        off = cf.get_editor_property("arms1p_framing_offset_cm")
        exp_off = spec["camera_feel"]["arms1p_framing_offset_cm"]
        if (
            abs(w - spec["windup_time"]) > 1e-3
            or abs(a - spec["active_time"]) > 1e-3
            or abs(r - spec["recovery_time"]) > 1e-3
            or abs(h - spec["hitstop_seconds"]) > 1e-3
            or abs(float(off.x) - exp_off[0]) > 1e-2
            or abs(float(off.y) - exp_off[1]) > 1e-2
            or abs(float(off.z) - exp_off[2]) > 1e-2
        ):
            raise RuntimeError(f"Saved DA read-back mismatch on node {nid}")
        verified_nodes.append({
            "node_id": nid,
            "W_ms": round(w * 1000.0, 1),
            "A_ms": round(a * 1000.0, 1),
            "R_ms": round(r * 1000.0, 1),
            "chain_ms": round(r * c * 1000.0, 1),
            "hitstop_ms": round(h * 1000.0, 1),
            "arms1p_framing_cm": [round(float(off.x), 2), round(float(off.y), 2), round(float(off.z), 2)],
        })

    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps({"nodes": verified_nodes}, indent=2) + "\n", encoding="utf-8")
    unreal.log("P5_1P_TUNE_OK")


if __name__ == "__main__":
    main()
