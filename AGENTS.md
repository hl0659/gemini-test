# Ashen Spire — Agent & Session Handoff Protocol

This file keeps work continuous across separate chats and sessions without relying on long chat histories.

## Mandatory Session Start Checklist
Before writing code, generating assets, or proposing changes:
1. Read `docs/ROADMAP.md` (current milestone & active tasks).
2. Read the latest entry in `docs/DEVLOG.md` (what was just completed, verified, or blocked).
3. Consult `docs/TECH_BLUEPRINT.md`, `docs/DESIGN_BIBLE.md`, or `docs/ASSET_SPEC.md` as relevant to your task.

## Non-Negotiable Rules
- **Do not invent unrequested features or modes** (e.g., no "laptop quality toggles", no unasked-for gameplay systems). Target hardware is an **i9-13900K + RTX 4080** (personal project, scales reasonably to midrange PC).
- **Stay inside the active milestone.** Deferred systems (crime/witnesses, full civilization economy, Floors 2–100, unscheduled classes) must not leak into current work.
- **Keep gameplay logic in clean C++ + DataAssets.** Never build complex RPG/combat logic in opaque Blueprint spaghetti via MCP. Use UE 5.8 native MCP / Editor Python for scene orchestration, imports, materials, and PCG wiring.
- **No blind one-shot primitive meshes.** Every Blender-generated or imported asset must pass the Normalization Gate (`docs/ASSET_SPEC.md`) and visual turnaround / Look-Dev verification before entering a map.
- **Respect the Meshy Token Budget.** Always confirm before spending Meshy tokens, log every spend in `docs/ASSET_SPEC.md`, and generate free concept images first so `image_to_3d` only runs on approved silhouettes.

## Mandatory Session End Checklist
Whenever a task or milestone makes meaningful progress:
1. Update checkboxes and active status in `docs/ROADMAP.md`.
2. Append a concise dated entry to `docs/DEVLOG.md` with: **What changed**, **How it was verified**, and **Exact Next Step**.
3. If any design or technical decision changed, update `docs/TECH_BLUEPRINT.md`, `docs/DESIGN_BIBLE.md`, or `docs/ASSET_SPEC.md` so the docs never drift from reality.
