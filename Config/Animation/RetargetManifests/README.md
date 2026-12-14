# Retarget manifests

One JSON file per retarget job for `tools/ue5_retarget_rig.py` (run with `tools/run_retarget_rig.ps1 -Manifest <this file>`).

Required fields: `manifest_name`, `target_profile`, `out_package_dir`, `report_path`, `clips`.
Each clip: `source_profile`, `out_name`, and `source_clip_path` or `source_clip_rel` (relative to the source profile's `vault_content_subdir`).
Optional per clip: `enable_root_motion`, `skip_standing_ground_gate`, `montage` {`name`, `is_attack`, ...}, `coil_windup`.
Optional per manifest: `timings_config_path`.

No manifests ship on `main` yet. The Ash Hound manifest (`ash_hound_fab_wolf.json`) is parked on `a4/ash-hound`
(Hayden 2026-12-14, Milestone C). `python tools/test_retarget_rig_profiles.py` validates every `*.json` here.
