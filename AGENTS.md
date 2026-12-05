# Ashen Spire — Agent & Session Handoff Protocol

This file keeps work continuous across separate chats and sessions without relying on long chat histories.

## Mandatory Session Start Checklist
Before writing code, generating assets, or proposing changes:
1. Read `docs/ROADMAP.md` (current milestone & active tasks).
2. Read the latest entry in `docs/DEVLOG.md` (kept trimmed to the last 2–3 sessions; historical entries live in `docs/DEVLOG_ARCHIVE.md`).
3. Use `docs/CODEBASE_MAP.md` to jump directly to exact files, assets, and UE 5.8 gotchas before searching. Only open `docs/TECH_BLUEPRINT.md`, `docs/DESIGN_BIBLE.md`, `docs/WORLD_BIBLE.md`, or `docs/ASSET_SPEC.md` when directly relevant to your task.
- **Subagent Exception:** Subagents MUST NOT re-read all project docs from scratch if the parent provided a concise task brief with target file paths.

## Token-Efficiency & Subagent Protocol
Keep token and quota burn disciplined across interactive sessions and overnight `/goal` runs:
- **Prefer Lean Topologies Over Agent Swarms:** Do not spawn multi-tier orchestrators, redundant explorer armies, or triple review panels (`Reviewer` + `Challenger` + `Auditor`). For overnight runs, use a flat lead + at most 1–2 focused workers, backed by **deterministic gates** (UBT compile, C++ tests, `ashen_normalize_qa.py` JSON, compact E2E summary) before any LLM review.
- **Strict Model Tiering:** Pass `Model: "flash"` (or `"flash_lite"`) for read-only codebase searches, log/error summarization, doc edits, test running, and visual QA. Reserve frontier (`inherit`) strictly for core C++ architecture, complex Blender IK/rigging, and hard root-cause bugs.
- **Isolate Visual / Video QA in Ephemeral `flash` Subagents:** Never call `read_file` on `.mp4` reels or turnaround `.png` sheets inside a long-lived coding/Blender worker (media tokens stay resident for every subsequent turn). Spawn a tiny 2-turn `flash` Visual QA subagent that inspects the file against explicit pass/fail criteria and returns a ≤10-line critique.
- **Targeted Reads Only:** For files >300 lines (especially `tools/blender/build_*.py`, `AshenCombatComponent.cpp`, `AshenEnemyCharacter.cpp`), grep for symbols/line numbers first and read only the needed `StartLine`–`EndLine` slice. Never read UE 5.8 engine source files (`D:\UE5\...`) unless fixing an undocumented engine crash.
- **Quiet Tool Outputs:** Pipe noisy build/test/Blender commands to logs or print only `PASS/FAIL` + error lines (≤40 lines stdout).
- **Keep `docs/DEVLOG.md` Compact:** Whenever `docs/DEVLOG.md` exceeds 3 sessions or ~8 KB, move older entries to `docs/DEVLOG_ARCHIVE.md`.

## Look-Dev & VFX Iteration Guardrails
- **Shared Gym Harness (No Copy-Paste Monoliths):** Always import shared UE5 gym helpers (`tools/lib/ue5_gym_common.py`) so new visual-baseline or asset look-dev scripts stay lean (`≤120` lines) instead of duplicating 400+ lines of map/importer/capture boilerplate across `vN` scripts.
- **Real Fluid Flipbooks for Organic VFX:** Never build organic fire, smoke, water, or magic from static crossed ribbons with scrolling 2D noise. Simulate real 3D fluid flipbooks (`6×6` or `8×8` looping SubUV sheets via Blender 5.2 Mantaflow + RTX 4080 Cycles) and drive them via frame-blended SubUV sprites/billboards.
- **Compact Shaders Over Python Node Spaghetti:** When authoring custom shader math in UE Python, prefer a concise HLSL `MaterialExpressionCustom` block (`15–40` lines) or data-driven `MaterialInstanceConstant` over hand-wiring 60+ individual `Add`/`Multiply`/`Lerp` nodes.
- **Verify Motion VFX & Animations via Real UE 5.8 `.mp4` + Deterministic Health Gate + Live-PIE Smoke:** Never judge animated VFX, skeletal animations, or combat solely from a single frozen still. Use `ue5_gym_common.capture_splitscreen_video_clip()` (which auto-runs `tools/pipeline/qa_video_health.py` for exposure/highlight-clipping/temporal-freeze checks) + `UAshenPillar2AssetBuilder::StartSkeletalAnimLoop()` / `AdvanceWorldForVideoCapture()` to watch real in-engine `.mp4` loops, and run `tools/run_pie_verify.ps1` (`AshenPIE.LiveDungeonGymSmoke`) for real DX12 live-PIE telemetry (`FPS`, `p95 ms`, movement, combat, flicker) before handing off to PIE.

## Non-Negotiable Rules
- **Do not invent unrequested features or lock unapproved canon.** Keep design docs flexible and playtest-driven—never write illustrative example skills or unapproved design details into docs as locked canon, and do not invent unrequested modes (e.g., no "laptop quality toggles"). Target hardware is an **i9-13900K + RTX 4080** (personal project, scales reasonably to midrange PC).
- **Respect the 4-Stage Solo+AI Workflow (`[FEEL / GREYBOX]` vs. `[VISUAL POLISH]`):**
  - During Stage 1 `[FEEL / GREYBOX]` tasks, **do NOT spend time on Blender rigging, Meshy sculpts, or visual/shader polish**—focus strictly on C++ feel, AI behavior, dungeon loop, and quick functional audio. Log any visual annoyances into the **Visual Parking Lot** in `docs/ROADMAP.md` for Stage 2.
  - Every PIE playtest handoff to the user MUST include a 2-line **Test Card**: `Judge ONLY: ...` and `Intentionally Rough (Ignore for now): ...`.
- **Tooling Freeze:** Do not install new MCP servers, AI models, or pipeline wrappers unless an active milestone deliverable hits a concrete blocker. Use the verified tools already in `tools/`.
- **Stay inside the active stage.** Deferred systems (crime/witnesses, full civilization economy, Floors 2–100, unscheduled classes) must not leak into current work.
- **Keep gameplay logic in clean C++ + DataAssets.** Never build complex RPG/combat logic in opaque Blueprint spaghetti via MCP. Use UE 5.8 native MCP / EngineWire / Editor Python for scene orchestration, imports, materials, and PCG wiring.
- **Stage-Gated Asset Quality:** Fast greybox/proxy meshes are encouraged in Stage 1 `[FEEL / GREYBOX]` sprints. For Stage 2+ `[VISUAL POLISH]` and shipping assets, every Blender-generated or imported hero asset must pass the Normalization Gate (`docs/ASSET_SPEC.md`) and visual verification before entering a map.
- **Respect the Meshy Token Budget.** Always confirm before spending Meshy tokens, log every spend in `docs/ASSET_SPEC.md`, and generate free concept images first so `image_to_3d` only runs on approved silhouettes—and only for enemies/props that already survived Stage 1 playtesting.

## Mandatory Session End Checklist
Whenever a task or milestone makes meaningful progress:
1. Update checkboxes and active status in `docs/ROADMAP.md`.
2. Append a concise dated entry to `docs/DEVLOG.md` with: **What changed**, **How it was verified**, and **Exact Next Step**.
3. If any design or technical decision changed, update `docs/TECH_BLUEPRINT.md`, `docs/DESIGN_BIBLE.md`, or `docs/ASSET_SPEC.md` so the docs never drift from reality.
