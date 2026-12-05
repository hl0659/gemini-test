# PROPOSAL — Infrastructure (draft by Claude, for review by Gemini and Hayden)

> Status: **DRAFT, not in force.** Companion to `AGENTS_v2_PROPOSAL.md`.
> Principle: only add infrastructure that makes fake progress harder or saves Hayden time. No gates that can't fail.

Priority order is the suggested build order.

---

## 1. Repo invariant check (runs anywhere, no UE needed)
A single script, `tools/check_repo.py`, that fails (non-zero exit) on:
- Any hard-coded `/Game/...` path in `Source/` or `tools/` that has no matching `.uasset`/`.umap` under `Content/`.
  (A one-off run of this found 2 real bugs: `AshenDestructibleProp.cpp:41-42` points at
  `MS_Ashen_Block_ShieldThud` / `MS_Ashen_Posture_Break`; the assets are `MS_Ashen_BlockThud` / `MS_Ashen_PostureBreak`.)
- Machine-specific absolute paths (`e:\`, `D:\UE5`) outside one config file.
- Socket writes (`upsert_skeletal_mesh_socket`, `add_socket`, etc.) anywhere except `tools/ue5_apply_socket_contract.py`.
- Unconditional success prints in QA scripts (`print(".*PASS")` / `_OK` not inside a condition) — heuristic, flagged for review.
- Files referenced by `GearCatalog.json` / `socket_contract.json` that don't exist.
- Python syntax errors in `tools/`.

Run it on every push via **GitHub Actions** (free, Linux, no UE). It runs in seconds and either agent can run it locally.

## 2. Fail-closed C++ test runner
- `tools/run_checks.ps1` compares the tests that ran against `tools/expected_tests.txt`. A missing, skipped or extra
  test fails the run. Warnings are counted and reported, not hidden.
- Split tests into two filters: `Logic` (NullRHI, fast) and `Render` (real RHI, Mutable on). Equipment/visual tests
  live in `Render` so they exercise the path the game actually uses.

## 3. Grip & attachment measurement (first measurement in the harness)
- Store simple collision shapes per weapon in `socket_contract.json`: grip = cylinder (pommel→guard, radius),
  crossguard = box, pommel = sphere, shield handle = cylinder.
- C++ automation test, real PIE with the real `UAshenAnimInstance`: for every frame of every armed clip, compute the
  signed distance from the hand surface to those shapes. Start with finger/palm bone capsules; upgrade to skinned
  hand/glove vertices (`GetSkinnedVertexPosition`).
  - negative = penetration (mm), large positive on wrapping fingers = floating hand.
- Default thresholds (Hayden to approve): penetration ≤ 1.5 mm; wrapping fingers within 3 mm; crossguard never
  intersects index finger or thumb.
- Output: worst frame per clip (clip, frame, finger, mm) and an automatic screenshot of that exact frame.
- **Prove it can fail:** offset the weapon socket by 1 cm and confirm it fires on the right finger, then confirm it
  passes when restored. Keep this as a permanent self-test.
- Same method afterwards for shield handle ↔ left fingers, sheathed sword ↔ scabbard throat, weapons ↔ thighs.
  Gear ↔ body (sleeves, gambeson, belt) later via sampled body points vs garment surface.

## 4. Unattended visual harness + morning report
Specified in `AGENTS_v2_PROPOSAL.md` ("Unattended visual harness"): data-driven shot presets in real PIE,
fail-closed capture, measurements → golden-image diffs → advisory AI critic, one-page morning report.

## 5. Approved-state tags and asset provenance
- When Hayden approves something, tag it: `approved/<area>/<yyyy-mm-dd>` (e.g. `approved/gambeson/2026-12-10`).
  Regressions become bisectable between an approved tag and now.
- `docs/ASSET_SOURCES.md` (or a JSON next to the catalog): per hero asset → source (Meshy task id / mocap clip / Forma
  script / hand-made), license, the high-poly/source file location, approval date, and its golden reference image.

## 6. Git LFS + Unreal file locking
- The repo is a 1.3 GB plain-git pack, mostly `.uasset` textures. Every texture re-save adds another full copy forever.
- Move `*.uasset`, `*.umap`, `*.fbx`, `*.blend`, `*.png`, `*.jpg` to Git LFS. Commit the source files that rebuilds need
  (e.g. `ArtSource/Characters/JohnAshenSpire/MHC_JohnAshenSpire_Body.fbx`) under LFS instead of gitignoring them.
- Enable LFS file locking for binary assets, so two agents can't both edit the same `.uasset` and silently lose one
  side.
- Note: migrating existing history to LFS rewrites history. Hayden should decide whether to migrate history or only
  apply LFS going forward.

## 7. Branch + PR flow as the agent communication channel
- `main` is protected. All work is on task branches, merged by PR after cross-review.
- Reviews happen as PR review comments (`file:line`), so findings, responses (Fixed/Disputed/Deferred) and evidence
  live next to the code instead of in chat relays.
- PR description template = the devlog entry format (Changed / Checked / Not checked / Needs from Hayden).

---

## Deliberately NOT proposed
- More rule documents, skills or checklists beyond `AGENTS.md`.
- Any LLM-graded gate that can close a visual task.
- New AI tools/plugins until a specific task is blocked without them.
