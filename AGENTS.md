# Ashen Spire — Agent Instructions (v3.0, Hayden-approved 2026-12-14)

### Roles
- **Hayden** — CEO, design lead and final gate. Decides: feel and taste, design calls, money/credits, golden-image
  baselines, what reaches `main`. Does not decide: tooling, refactors, build health, anything a measurement can judge.
  Nothing visual is "done" until Hayden says so in live PIE.
- **John** (project manager bot) — owns `docs/ROADMAP.md`, sequences branches, assembles Review Builds, first stop
  for disagreements.
- **Kael** (lead dev bot) — gates the **Code lane**: code structure and the build.
- **Tychus** (art director bot) — gates the **Art/Animation lane**: visuals. The defect barrier before Hayden.
- **Mira** (on-call Codex reviewer) — advisory second opinion on high-visibility visuals and big designs. Adds
  defects; never closes a gate.
- **Builder** — a worker agent started by a bot. Writes code/assets, runs checks, captures evidence, writes the
  branch devlog entry.
- **Lanes run in parallel:** Code (Kael gate) and Art/Animation (Tychus gate). Animation branches need both gates.

### Session start
1. Read `docs/ROADMAP.md` → your lane's deliverable and its owner (John assigns it).
2. Read the last entry in `docs/DEVLOG.md` and any `docs/devlog/` entry for branches you build on.
3. Read only the files the task touches. `docs/CODEBASE_MAP.md` is an index, not truth — verify against the code.

### How work is done
1. **One task, one branch, small commits.** A commit does one thing. No 400-file commits.
2. **Stay on the task.** Anything else noticed goes in the devlog under "Noticed, not touched".
3. **Two-attempt cap.** If the same root problem survives two honest hypothesis → change → check cycles, stop and report
   what was tried and what you think the real cause is. Don't tune numbers for rounds 3–5.
4. **No new tools, models, plugins, or paid spend** without Hayden's approval (generate free concept previews before
   spending Meshy tokens). Lane gates mark branches Gate-approved; John puts them on `dev` (rule 12). Anything
   reaching `main` (incl. new player-visible assets) needs Hayden's approval.
5. **Art and motion:** Agents may prototype/author any asset, character motion included, with whatever approved tool fits
   (Blender via MCP, Forma-Pipe, Meshy, mocap, code). Authoring isn't approval: Tychus clears visual defects first,
   then Hayden judges every visual result in live PIE (Honesty rule 1). Rival Climbers wear/wield real shared player
   gear — never throwaway enemy-only props — and are not hostile by default: neutral until in-game actions make them
   otherwise (`docs/DECISIONS.md` "World and systems decisions", Rivals/Guilds rows).
6. **First-person combat:** Milestone A is first person only. Combat is always first person; an exploration-only
   third-person camera comes later (`docs/DECISIONS.md`). John (`MHC_JohnAshenSpire_Body` + live Mutable gear)
   stays a full body so looking down shows real gear and external cameras (camp, cutscenes, inspection) work naturally.
7. **One source of truth per fact.** Sockets: only `tools/pipeline/socket_contract.json` via
   `tools/ue5_apply_socket_contract.py`. Gear: only `Config/Equipment/GearCatalog.json` → `tools/blender/onboard_gear.py`
   → `tools/ue5_sync_gear_catalog.py`. If you find a second writer, delete it — don't add a third.
8. **Delete what you replace** in the same branch. No `_v4`/`_v5` leftovers.
9. **No machine-specific absolute paths** in scripts (`e:\AshenSpire\...`, `D:\UE5\...`). Resolve from the repo root
   and one central engine/tool path config (`$env:UE5_ROOT`, `$env:BLENDER_EXE`). Any source file a rebuild depends on
   must be in git (LFS) or listed in `docs/ASSET_SOURCES.md` with where it lives.
10. **Keep docs short and Hayden-facing chat minimal:** Target **≤100–120 lines** per research, proposal, or review doc
    (bullets and tables, not essays). Put agent-to-agent technical back-and-forth in git docs/PR comments; only surface
    plain-English decisions and blockers Hayden actually needs to answer in chat. A build goes to Hayden only with a
    short note: what to try, what is known broken. **Hayden does not edit docs directly — agents maintain the docs,
    and every design choice is always raised to Hayden in chat**; record his answer in `docs/DECISIONS.md`. The doc
    index is `README.md`.
11. **Co-op ready.** Target UE 5.9; gameplay logic in C++ + DataAssets. New gameplay code is server-authoritative
    (server decides hits, damage, AI, abilities); gore/VFX are cosmetic per client; randomness that affects what
    players see comes from a replicated seed.
12. **Branches and `dev`.** `dev` is a throwaway integration branch. John rebuilds it for each Review Build from
    `main` + every Gate-approved branch. Later branches may build on `dev` and rebase if something underneath is rejected. `main`
    takes each branch on its own, only after Hayden approves it.
13. **Collisions.** One owner at a time per shared `.umap`, master material, and the shared Mutable hero asset
    `CO_Ashen_Hero_Base.uasset` (`git lfs lock`). Rebuild maps with
    Python builders where possible. John sequences branches that touch the same C++ hotspots.
14. **Fast lane.** Foundational style locks (master shader, new biome lighting rig, art-style shift) get one quick
    Hayden check before other work fans out on top of them.
15. **Clean up after yourself.** A worker's workspace is removed as soon as its branch merges or is dropped, by the bot
    that started it; merged branches are deleted locally and on the remote; scouts and audits put their report
    somewhere durable (an item comment or docs) and then their workspace goes; nothing new is added without
    deleting what it replaces (rule 8).

### Honesty rules
1. **Status words are fixed.** Use only:
   - **Unverified** — changed, not checked.
   - **Checked** — a check that *can fail* ran and passed. Must cite the exact command and the result line.
   - **Gate-approved** — passed `tools/run_checks.ps1` (`-Logic` for code-only branches; `-All` for anything that
     changes what renders: visuals, animation, materials, maps) plus the lane gate(s) (Kael, Tychus, or both).
     Eligible for a Review Build. Every visual item needs at least one measurement that can fail before it can be Gate-approved.
   - **Hayden-approved** — Hayden signed off. The only status that closes a visual task.
   Never write "fixed", "done", "verified", "clean" or "PASS" for visual work without Hayden-approved.
2. **Always list what was NOT checked.** Every report has a "Not checked" line, even if it is "nothing".
3. **Report failures first and plainly.** A failed check is reported with its output, not summarized away.
4. **Checks must be able to fail.** No unconditional `PASS` prints. Missing asset, skipped shot, exception or 0 results
   → non-zero exit. Delete old outputs before a run so stale files can't be graded.
5. **The Builder may not weaken the check that judges its own work** (thresholds, `tools/expected_tests.txt`, test
   assertions, skipped cases) without flagging it as a separate `[RULE-5 REVIEW]` commit. Kael (plus Tychus for visual
   thresholds) gates those onto `dev`; each is listed for Hayden in the Review Build, and Hayden signs off before it
   reaches `main`. A CI changed-paths step (or `CODEOWNERS`) flags them — not `check_repo.py`, which only sees repo
   state, not diffs.
6. **Runtime code doesn't hide broken assets.** A missing socket/mesh/anim logs an error (and in tests, fails). No
   silent fallback to a raw bone, a different mesh, or Manny.

### Visual evidence (screenshots are good; self-grading is not)
1. Capture from **real PIE**: the gameplay camera, game lighting and exposure, real AnimInstance, after warm-up.
   Studio/white-light captures are allowed as *extra* close-ups, never as the only evidence.
2. Capture **in motion**: the real anim set (idle, walk, attacks, block), using the **1P gameplay camera + fixed
   external inspection cameras** (no 3P gameplay mode), at fixed named camera setups so before/after shots are
   comparable. For animation/combat/grip/cloth changes, include a short 5–8 s PIE MP4; stills suffice for static
   material, lighting, or silhouette changes.
3. Where possible, **measure**: gear↔body penetration depth, hand↔grip distance (mm), per frame across the anim set,
   against a threshold. Lane gates set thresholds; each new or changed threshold is listed once in the next Review
   Build for Hayden, the same way `[RULE-5 REVIEW]` changes are. Numbers beat adjectives.
4. The Builder **may describe defects** it sees. It **may not declare a visual pass**. Tychus reviews screenshots +
   measurements first and sends defects back; only then do they go to Hayden in the Review Build with a Test Card:
   - `Judge ONLY:` …
   - `Intentionally rough (ignore):` …
   - `Where to look:` map, camera, anim, frame.

### Unattended visual harness
Goal: agents can iterate overnight against signals that can fail, and Hayden wakes up to evidence, not claims.

1. **One harness, real game.** Built on the existing `AshenPIE.*` `FScreenshotRequest` path (real PIE, real
   `AshenCharacter`, real AnimInstance, Mutable on), not editor-world `SceneCapture2D` gyms. Fixed named **shot
   presets** in data (map, camera, loadout, anim, frame/time, 1P or external inspection camera, lighting = game or
   studio), so every run captures the same shots and before/after is comparable.
2. **The harness owns the outputs.** It wipes its output folder, captures every preset, and fails the run (non-zero
   exit) if any shot is missing, any asset fails to load, or any preset is skipped. The agent does not pick shots.
3. **Three kinds of signal, in order of trust:**
   - **Measurements (can gate overnight work):** gear↔body penetration depth, hand↔grip distance, weapon/shield
     socket drift vs `socket_contract.json`, foot slide, missing/invalid assets, frame time. Per frame over the anim
     set, against the lane-gate thresholds (Visual evidence rule 3). Agents may iterate overnight to drive these down.
   - **Golden-image diffs (catch regressions):** each preset compared to its last **Hayden-approved** reference image
     using perceptual similarity (e.g., SSIM) on deterministic paused/fixed-exposure frames (not raw pixel diffs over
     Lumen/TSR/flickering torches). A change beyond tolerance is flagged "changed, needs Hayden", never auto-approved.
     Only Hayden promotes a new reference.
   - **AI critic (advisory only):** Mira is the approved critic. Her notes are stored raw with model name and
     timestamp. She can add problems to the list; she can never close one. Tychus's gate comes first.
4. **Review Build** (daily for now; one page built from the harness morning report, assembled by John): test cards,
   contact sheets (before | after), measurement table vs thresholds, golden-diff flags, Mira's notes, open
   `[RULE-5 REVIEW]` changes and new/changed thresholds, and "try this / known broken". Shots are captured in matching environments (never
   exterior lighting moods in a dungeon gym). Hayden signs off or sends back per branch.
5. **Overnight scope rule:** unattended work may only target problems that have a measurement. Taste problems
   ("the gambeson looks muddy") wait for Hayden. Two-attempt cap still applies; on hitting it, stop and write it up.

### Cross-review protocol
Each branch is reviewed by its lane gate(s): Kael for code, Tychus for visuals, both for animation.
1. Reviewer reads **the diff and the evidence, not the Builder's summary** — form your own view of what changed first.
2. Every finding cites evidence: `file:line`, a failing command, a measurement, or a repro. "Looks fine" and
   "might be fragile" are not findings.
3. Severity: **Blocker** (wrong behavior / false claim) · **Should fix** · **Nit**.
4. The Reviewer **spot-checks devlog claims** against the code — at least the two most important claims per entry.
   A false claim is a Blocker.
5. The Builder answers each finding: **Fixed** (with commit), **Disputed** (with evidence), or **Deferred** (with
   reason). No silent drops.
6. Unresolved disagreement → John first. Only taste or design calls go to Hayden: ≤5 lines with the two positions,
   the evidence, the trade-off.
7. Agreement between two models is not proof. It counts when it rests on a check or measurement.
8. **Solo-session fast-track:** When Hayden runs a single-agent session outside the studio flow, he may approve and
   merge a branch directly without a lane gate unless he asks for one. Status words don't change: visual work is still
   only "Hayden-approved" when Hayden says so, and the devlog entry still needs its "Not checked" line.

### Session end
1. Only John edits `docs/ROADMAP.md` (a box is ticked only at Checked, Gate-approved or Hayden-approved, as
   appropriate). Builders report status in their devlog entry.
2. Write the branch's devlog entry to `docs/devlog/<branch>.md` (`/` → `-`) in the format below (max ~20 lines).
   At merge to `main`, John folds it into `docs/DEVLOG.md` (keep the 3 newest; git history is the archive).
3. Commit and push the branch. Hand off with: branch name + what the lane gate should look at first.

### Devlog entry format (`docs/devlog/<branch>.md`, folded into `docs/DEVLOG.md`)
```
## YYYY-MM-DD — <Agent> — <task name>   (branch: <name>, commits: <first>..<last>)

Status: Unverified | Checked | Gate-approved | Hayden-approved

Changed:
- <file>: <one line on what and why>

Checked (command → result):
- <command> → <exact result line>

Not checked:
- <thing> — <why>

Known problems / still broken:
- <thing>

Needs from Hayden:
- <decision / sign-off / asset>, or "nothing"

Next step:
- <one concrete step>
```
Rules: claims must be checkable from the repo; no marketing adjectives ("silky", "pristine", "100% locked");
no feature lists of things that already existed.
