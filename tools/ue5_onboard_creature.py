"""One onboarding path for every creature (C3): import + gore from Config/Creatures/<id>.json.

Run headless (never with an editor open on this checkout):
  .\\tools\\run_ue_python.ps1 -Script tools/ue5_onboard_creature.py -Marker CREATURE_ONBOARD_OK `
      -ScriptArgs @("--creature", "Goblin", "--steps", "import,gore")

Steps run in order import -> gore. "retarget" is reserved for C3 phase 2 and fails with "not yet".
The profile is validated (tools/lib/creature_profile.py) before any asset is touched. Prints
CREATURE_ONBOARD_OK only when every requested step finished; any failure raises (no marker).
"""
import argparse
import json
import os
import sys

_TOOLS = os.path.dirname(os.path.abspath(__file__))
for _p in (_TOOLS, os.path.join(_TOOLS, "lib")):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import creature_profile  # noqa: E402


def main() -> None:
    ap = argparse.ArgumentParser(prog="ue5_onboard_creature.py")
    ap.add_argument("--creature", required=True, help="profile id: Config/Creatures/<id>.json")
    ap.add_argument("--steps", required=True, help="comma list of: " + ", ".join(creature_profile.STEPS))
    env_args = os.environ.get("ASHEN_SCRIPT_ARGS")
    args = ap.parse_args(json.loads(env_args) if env_args else sys.argv[1:])

    profile = creature_profile.load(args.creature)
    steps = creature_profile.parse_steps(args.steps, profile)
    gore_cfg = creature_profile.load_gore_config(profile)
    missing = creature_profile.missing_local_sources(profile, steps)
    if missing:
        raise RuntimeError("missing local source(s), see docs/ASSET_SOURCES.md for how each is generated:\n  "
                           + "\n  ".join(missing))

    import unreal  # noqa: E402  (only inside the editor)
    import ue5_apply_socket_contract  # noqa: E402

    if "import" in steps:
        import ue5_asset_import  # noqa: E402
        apply_contract = None
        if "socket" in profile["import"]:
            apply_contract = getattr(ue5_apply_socket_contract, profile["import"]["socket"]["apply"])
        ue5_asset_import.run_import_step(profile, gore_cfg, apply_contract)
    if "gore" in steps:
        import ue5_gore_import  # noqa: E402
        ue5_gore_import.run_gore_step(profile, gore_cfg, profile["gore_config"])
    unreal.log(f"CREATURE_ONBOARD_OK creature={args.creature} steps={','.join(steps)}")


if __name__ == "__main__":
    main()
