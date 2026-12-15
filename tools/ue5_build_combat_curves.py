"""Build /Game/Data/Combat/Curve_PushStaggerDecay (UCurveFloat) for grounded VT2 push stagger slide.

Runs inside UnrealEditor-Cmd.exe (-Run=PythonScript -NullRHI -Unattended -NoSplash).
Normalized time [0.0..1.0] -> smooth grounded friction braking curve (integral ~0.51).
"""
from __future__ import annotations

import unreal

PKG_DIR = "/Game/Data/Combat"
ASSET_NAME = "Curve_PushStaggerDecay"
PKG_PATH = f"{PKG_DIR}/{ASSET_NAME}"

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def main():
    eal.make_directory(PKG_DIR)
    if eal.does_asset_exist(PKG_PATH):
        curve = unreal.load_asset(PKG_PATH)
        if not isinstance(curve, unreal.CurveFloat):
            eal.delete_asset(PKG_PATH)
            curve = None
    else:
        curve = None

    if curve is None:
        factory = unreal.CurveFloatFactory()
        curve = at.create_asset(ASSET_NAME, PKG_DIR, unreal.CurveFloat, factory)
        if curve is None:
            raise RuntimeError(f"Failed creating UCurveFloat at {PKG_PATH}")

    # Populate normalized [0..1] grounded braking curve
    keys = [
        (0.00, 1.00),
        (0.25, 0.85),
        (0.60, 0.42),
        (0.85, 0.12),
        (1.00, 0.00),
    ]
    # Try RichCurve Python API (UE 5.x)
    fc = curve.get_editor_property("float_curve")
    if hasattr(fc, "reset"):
        fc.reset()
    elif hasattr(fc, "keys"):
        fc.set_editor_property("keys", [])

    rich_keys = []
    for t, v in keys:
        k = unreal.RichCurveKey()
        k.set_editor_property("time", float(t))
        k.set_editor_property("value", float(v))
        k.set_editor_property("interp_mode", unreal.RichCurveInterpMode.RCIM_CUBIC)
        k.set_editor_property("tangent_mode", unreal.RichCurveTangentMode.RCTM_AUTO)
        rich_keys.append(k)
    fc.set_editor_property("keys", rich_keys)
    curve.set_editor_property("float_curve", fc)

    # Readback verify (fail-closed!)
    v0 = float(curve.get_float_value(0.0))
    v5 = float(curve.get_float_value(0.5))
    v1 = float(curve.get_float_value(1.0))
    if abs(v0 - 1.0) > 0.02 or v5 <= 0.30 or v5 >= 0.75 or abs(v1) > 0.02:
        raise RuntimeError(f"Curve_PushStaggerDecay readback failed: v(0)={v0:.3f}, v(0.5)={v5:.3f}, v(1)={v1:.3f}")

    if not eal.save_loaded_asset(curve, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving {PKG_PATH}")
    print(f"COMBAT_CURVE_OK path={PKG_PATH} v0={v0:.3f} v05={v5:.3f} v1={v1:.3f}")


if __name__ == "__main__":
    main()
