# Ashen Spire — Engineering & Session Contract

## Session Start
1. Read `docs/ROADMAP.md` (current truth & active step).
2. Read the latest entry in `docs/DEVLOG.md` (keep trimmed to last 2–3 sessions; older entries in `docs/DEVLOG_ARCHIVE.md`).
3. Use `docs/CODEBASE_MAP.md` to jump directly to exact files before searching.

## Core Engineering Rules (No Theater, No Band-Aids)
- **The User's Eyes in Live PIE Are the Visual Gate:** Never claim visuals, gear fit, hands, materials, or animations "PASS" from `-NullRHI` unit tests, JSON metrics, or self-graded screenshots. Logic tests prove logic only.
- **Fail Loudly — Zero Silent Fallbacks:** Missing canonical meshes, missing sockets (`weapon_r_socket`, `shield_l_socket`, `scabbard_hip_l`), failed Mutable compiles, or missing PIE worlds/cameras must log `Error` or fail tests non-zero—never silently attach to raw bones or return `true`.
- **Single Source of Truth:**
  - Sockets: `tools/pipeline/socket_contract.json` + `tools/ue5_apply_socket_contract.py` ONLY. Never hardcode conflicting socket transforms elsewhere.
  - Modular gear: `Config/Equipment/GearCatalog.json` + `tools/blender/onboard_gear.py` + `tools/ue5_sync_gear_catalog.py` → `/Game/Data/DT_AshenGear` → `CO_Ashen_Hero_Base`. Never create one-off per-item conform/import scripts; delete dead scripts immediately.
- **100% First-Person Gameplay:** No free-roam 3P gameplay camera. John (`MHC_JohnAshenSpire_Body` + live Mutable gear) remains a full body so looking down shows real gear and full-body world actions (sitting at camp, resting, etc.) work naturally.
- **Keep Gameplay Logic in C++ + DataAssets:** Target UE 5.9 (`D:\UE5\UE_5.9`) on i9-13900K + RTX 4080. Keep commits small, focused, and bisectable.
- **Organic Assets vs. Code:** Never hand-author organic character animations in Python keyframes, organic sculpts in code, or 2D-ribbon fire. Use real mocap/retargeting, Blender Mantaflow flipbooks, and dedicated 3D tools.
- **Token Discipline:** Always confirm with the user before spending Meshy tokens, and generate free concept previews first.
- **Stay Lean:** Prefer targeted file reads, quiet command logs, and `Model: "flash"` for simple searches/summaries; reserve frontier models for C++ architecture, rigging, and root-cause debugging.

## Session End
1. Update `docs/ROADMAP.md` and append a short, strictly factual entry to `docs/DEVLOG.md` (never claim a fix unless verified in the code/output).
2. Commit small, clean checkpoints.
