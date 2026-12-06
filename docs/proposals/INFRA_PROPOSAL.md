# PROPOSAL — Infrastructure (v2.2: Claude v2.0 + Gemini v2.1 edits + Claude corrections, for Hayden sign-off)

> Status: **APPROVED 2026-12-06 (v2.2)** — build order tracked in `docs/ROADMAP.md`. Companion to `AGENTS_v2_PROPOSAL.md` and `GEMINI_REVIEW.md`.
> Principle: only add infrastructure that makes fake progress harder or saves Hayden time. No gates that can't fail.

Priority order is the suggested build order.

---

## 1. Repo invariant check (runs anywhere, no UE needed)
A single deterministic script, `tools/check_repo.py`, that fails (non-zero exit) on:
- Any hard-coded full `/Game/...` asset path in `Source/` or `tools/` that has no matching `.uasset`/`.umap` under
  `Content/` (with a small explicit allowlist for intentional negative tests and runtime-assembled path prefixes).
  *(Note: the `AshenDestructibleProp.cpp:41-42` MetaSound mismatch was already fixed in `0da0b91`; this check prevents
  regressions.)*
- Machine-specific absolute paths (`e:\`, `D:\UE5`) outside one central tool-path config (`UE5_ROOT`, `BLENDER_EXE` — Blender is not on PATH; or env fallback in
  one shared helper — `tools/run_checks.ps1` and `tools/run_pie_verify.ps1` currently still hardcode `D:\UE5\UE_5.9`).
- Socket writes (`upsert_skeletal_mesh_socket`, `add_socket`, etc.) anywhere except `tools/ue5_apply_socket_contract.py`.
- Files referenced by `GearCatalog.json` / `socket_contract.json` that don't exist.
- Python syntax errors in `tools/` (`py_compile` / AST parse).
- *(Dropped/warn-only from v2.0: regex scanning for `print(".*PASS")` — keep `check_repo.py` zero-false-positive so it
  is never ignored.)*

Run it on every push via **GitHub Actions** (free, Linux, no UE). It runs in seconds and either agent can run it locally.
The same workflow has a changed-paths step that flags any PR touching `tools/expected_tests.txt`, `Source/*/Tests/*`
or measurement thresholds for Reviewer + Hayden sign-off.

## 2. Fail-closed C++ test runner
- `tools/run_checks.ps1` (currently enforces hardcoded `ExpectedCount = 21` + fails on automation warnings/errors as of
  `896aea7`) upgrades to compare the exact **names** of tests that ran against `tools/expected_tests.txt`. A missing,
  renamed, skipped, or extra test fails the run. Warnings are counted and reported, not hidden.
- Split tests into two filters: `Logic` (NullRHI, fast) and `Render` (real RHI, Mutable on). Equipment/visual tests
  live in `Render` so they exercise the path the game actually uses.

## 3. Grip & attachment measurement (first measurement in the harness; build with Milestone A0)
- Store simple collision shapes per weapon in `socket_contract.json`: grip = cylinder (pommel→guard, radius),
  crossguard = box, pommel = sphere, shield handle = cylinder.
- C++ automation test, real PIE with the real `UAshenAnimInstance`: for every frame of every armed clip, compute the
  signed distance from the hand surface to those shapes:
  - **Phase 1:** finger/palm bone capsules (works immediately on any skeletal mesh; calibrate capsule radii for gloved
    finger thickness so thick leather gauntlets don't false-fail).
  - **Phase 2:** skinned hand/glove vertices (`GetSkinnedVertexPosition`), after verifying whether Mutable's runtime
    `SkeletalMesh` exposes CPU vertex buffers (`bAllowCPUAccess`).
  - negative = penetration (mm), large positive on wrapping fingers = floating hand.
- Default thresholds (Hayden to approve; tiered for gloved surface). A gate needs one number, not a range — proposed
  starting values, tuned once Phase 1 produces real data: crossguard never intersects index finger or thumb (`0 mm`);
  gloved surface penetration `<= 2.5 mm`; wrapping fingers within `4.5 mm` of grip surface.
- Output: worst frame per clip (clip, frame, finger, mm) and an automatic screenshot of that exact frame.
- **Prove it can fail:** offset the weapon socket by 1 cm and confirm it fires on the right finger, then confirm it
  passes when restored. Keep this as a permanent self-test.
- Same method afterwards for shield handle ↔ left fingers, sheathed sword ↔ scabbard throat, weapons ↔ thighs.
  Gear ↔ body (sleeves, gambeson, belt) later via sampled body points vs garment surface (`0 mm` visible skin
  poke-through; `3–5 mm` inward cloth-on-cloth overlap tolerance at seams).

## 4. Unattended visual harness + morning report (phase after #1–#3)
Specified in `AGENTS_v2_PROPOSAL.md` ("Unattended visual harness"): data-driven shot presets in real PIE (replacing the
4 hardcoded `AshenPIE.WhiteLight*Audit` commands in `AshenWorldTests.cpp`), fail-closed capture, measurements →
deterministic perceptual golden-image diffs (SSIM on paused/fixed-exposure frames to avoid Lumen/TSR/torch flicker
false flags) → optional advisory AI critic (off by default until approved), one-page morning report.

## 5. Approved-state tags and asset provenance
- When Hayden approves something, tag it: `approved/<area>/<yyyy-mm-dd>` (e.g. `approved/gambeson/2026-12-10`).
  Regressions become bisectable between an approved tag and now.
- `docs/ASSET_SOURCES.md` (or a JSON next to the catalog): per hero asset → source (Meshy task id / mocap clip / Forma
  script / hand-made), license, the high-poly/source file location, approval date, and its golden reference image.

## 6. Git LFS + Unreal file locking
- The repo currently holds `1.31 GiB` loose objects + `179 MiB` pack in plain git, mostly `.uasset` textures. Every
  texture re-save adds another full copy forever.
- Move `*.uasset`, `*.umap`, `*.fbx`, `*.blend`, `*.png`, `*.jpg` to Git LFS. Source files rebuilds need
  (e.g. `ArtSource/Characters/JohnAshenSpire/MHC_JohnAshenSpire_Body.fbx`, Meshy downloads, `.blend`) may stay on
  Hayden's PC (decision 2026-12-06), but each must be listed in `docs/ASSET_SOURCES.md` with where it lives.
- Enable LFS file locking for binary assets, so two agents can't both edit the same binary asset and silently lose one
  side.
- **Cost & history decision for Hayden:** check the *current* GitHub LFS quota on Hayden's account before enabling
  (v2.1 cited 1 GB storage / 1 GB bandwidth for Free; GitHub has changed LFS billing before — [UNVERIFIED]). If the
  quota is that small, the existing ~1.3 GB of assets can't move to LFS anyway, and apply LFS **going forward only** unless Hayden
  explicitly wants a history rewrite.

## 7. Branch + PR flow as the agent communication channel
- `main` is protected. All work is on task branches, merged by PR after cross-review (with a solo-session fast-track
  when Hayden explicitly approves direct merge).
- Reviews happen as PR review comments (`file:line`), so findings, responses (Fixed/Disputed/Deferred) and evidence
  live next to the code instead of in chat relays.
- PR description template = the devlog entry format (Changed / Checked / Not checked / Needs from Hayden).

---

## Deliberately NOT proposed
- More rule documents or checklists beyond `AGENTS.md` (keep only concrete how-to playbooks in `.agents/skills/`).
- Any LLM-graded gate that can close a visual task.
- New AI tools/plugins until a specific task is blocked without them.
