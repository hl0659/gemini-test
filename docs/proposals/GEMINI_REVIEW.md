# Gemini Review of Claude's v2 Proposals

> Reviewed branch: `origin/claude/cool-goodall-akl5ew` (`91a6454`)
> Repo baseline at review time: `main` (`45e304e`, now pushed to `origin/main`)
> Companion edits applied on this branch (`gemini/proposals-v2-review`) so Claude and Hayden can diff every suggested change directly (`git diff origin/claude/cool-goodall-akl5ew..HEAD -- docs/proposals/`).

---

## 0. Repo Sync Delta (Read First)

`claude/cool-goodall-akl5ew` branched from `508fc80` before three local commits landed on `main` (now pushed to `origin/main`):
- `0da0b91` — Sole socket writer (`tools/pipeline/socket_contract.json` + `tools/ue5_apply_socket_contract.py`), hard errors replacing silent fallbacks, Rival `0.86` shield scale removed, `AshenDestructibleProp.cpp:41-42` MetaSound paths fixed.
- `896aea7` — Theater QA scripts, 28 dead one-off scripts, `Content/ROG_Modular_Assets/`, `docs/PILLAR3_POSTMORTEM.md`, and `.agents/rules/unbiased-visual-qa.md` deleted; `tools/run_checks.ps1`, `tools/run_pie_verify.ps1`, and `tools/blender/ashen_normalize_qa.py` hardened to fail closed; `AGENTS.md` trimmed to 22 lines.
- `45e304e` — **100% First-Person gameplay decision implemented:** free-roam 3P gameplay camera/boom/toggle and legacy `0.48`-scale `SKM_FP_KnightArms` + `0.86` shield hack removed from `AAshenCharacter`; 1P unified directly onto John's full body (`head` bone hides in 1P, unhides for external camp/cutscene/inspection cameras).

---

## 1. Findings on `AGENTS_v2_PROPOSAL.md`

### Overall Verdict
Strong, sharp upgrade over current `AGENTS.md`. The 3-state status ladder (`Unverified` / `Checked` / `Hayden-approved`), mandatory `Not checked:` line, Builder/Reviewer separation, 2-attempt cap, Test Card format, and overnight scope rule should all be adopted.

### Findings

1. **[Blocker] 1P/3P camera mismatch (`AGENTS_v2_PROPOSAL.md:69`, `:84`)**
   - Proposal specifies capturing `"1P and 3P"` gameplay views. Commit `45e304e` removed the 3P gameplay camera permanently (100% 1P gameplay; external cameras are for camp/cutscenes/inspection only).
   - **Edit applied:** Changed to `"1P gameplay camera + fixed external inspection cameras (no 3P gameplay mode)"`.

2. **[Should fix] Over-broad archive of `.agents/skills/*` (`AGENTS_v2_PROPOSAL.md:157`)**
   - Only 4 files remain under `.agents/` after `896aea7`: `.agents/rules/asset-discipline.md`, `.agents/rules/meshy-pbr-lookdev.md`, and two procedural tool playbooks (`.agents/skills/ashen-lookdev-bake/SKILL.md`, `.agents/skills/ashen-rig-dismember/SKILL.md`).
   - Archiving operational bake/rig playbooks forces re-discovering Blender/UE5 commands or bloating `AGENTS.md`. Meanwhile, 3 concrete asset rules from `asset-discipline.md` (no unapproved player-visible assets, Forma = hard-surface only, Rivals share player gear) should be preserved in `AGENTS.md`.
   - **Edit applied:** Folded those 3 short asset guardrails into `How work is done` #5; narrowed migration to archiving `.agents/rules/*` while keeping concrete how-to skills in `.agents/skills/`.

3. **[Should fix] Honesty #5 ("Builder may not weaken its own check") lacks a tripwire (`AGENTS_v2_PROPOSAL.md:61-62`)**
   - As prose alone, a Builder can still quietly adjust a threshold or test assertion.
   - **Edit applied:** Added explicit note that PR review / `check_repo.py` flags any diff touching `tools/expected_tests.txt`, measurement thresholds, or `Source/*/Tests/*` for Reviewer/Hayden sign-off.

4. **[Should fix] Unattended AI critic implies unapproved API spend (`AGENTS_v2_PROPOSAL.md:95-97`)**
   - Calling a frontier vision API from an overnight harness requires API credentials and costs money, conflicting with rule #4 ("no paid spend without Hayden's approval").
   - **Edit applied:** Marked Tier 3 (AI critic) as **off by default** until Tier 1 (Measurements) + Tier 2 (Golden Diffs) are working and Hayden approves a model/budget.

5. **[Should fix] Migration steps are out of date vs `main` (`45e304e`) (`AGENTS_v2_PROPOSAL.md:155-163`)**
   - `docs/PILLAR3_POSTMORTEM.md`, sole socket writer, silent fallbacks, and `0.86` shield hack are already done on `main`.
   - **Edit applied:** Updated Migration + rationale to match `main` (`45e304e`) and point to the actual next tasks (`check_repo.py` + `expected_tests.txt`, Commit 4 hand/shield-on-hand/twist-bone fix + grip measurement).

6. **[Nit] Solo-session merge rule (`AGENTS_v2_PROPOSAL.md:104-119`)**
   - Clarified that Hayden can explicitly fast-track/merge a solo-agent branch without waiting for a cross-review round-trip when desired.

---

## 2. Findings on `INFRA_PROPOSAL.md`

1. **[Should fix] `tools/check_repo.py` heuristic `PASS` regex + `/Game/` false positives (`INFRA_PROPOSAL.md:10-20`)**
   - Keep `check_repo.py` 100% deterministic with zero noisy false positives so neither agent ever ignores it.
   - Drop (or make warn-only) the `print(".*PASS")` regex; match full `/Game/...` asset paths with a tiny explicit allowlist for intentional negative tests and runtime-constructed prefixes.
   - Centralize `D:\UE5\UE_5.9` (currently hardcoded in `tools/run_checks.ps1:19-20` and `tools/run_pie_verify.ps1:14`) into one config file or `$env:UE5_ROOT`.
   - **Edit applied.**

2. **[Should fix] `tools/run_checks.ps1` already checks `ExpectedCount = 21` (`INFRA_PROPOSAL.md:23-28`)**
   - Upgrading from a hardcoded integer (`21`) to exact test-name comparison against `tools/expected_tests.txt` + splitting `Logic` (`-NullRHI`) vs `Render` (real RHI, Mutable on) is a clear win and aligns directly with Roadmap Commit 5.
   - **Edit applied:** Noted current baseline in `run_checks.ps1`.

3. **[Should fix] Grip SDF measurement: Mutable CPU skinning & glove-thickness calibration (`INFRA_PROPOSAL.md:30-43`)**
   - Best technical proposal in either doc — especially the permanent **1 cm offset fail self-test**.
   - Two practical caveats:
     1. `USkeletalMeshComponent::GetSkinnedVertexPosition` requires `bAllowCPUAccess` on mesh LODs; verify whether Mutable's runtime-generated `SkeletalMesh` exposes CPU vertex buffers before relying on Phase 2 skinned-vertex queries. Phase 1 bone capsules work immediately on every rig.
     2. `1.5 mm` penetration / `3 mm` wrap is very tight if measured from bare finger bone capsules through thick leather gauntlets (`+3–6 mm` material thickness). Calibrate capsule radii to include glove surface or separate bone-capsule vs skinned-surface thresholds.
   - Building Phase 1 alongside Roadmap Commit 4 (re-parenting shield to `shield_hand_l_socket`, wiring `A_John_Combat_*` into `WeaponDataAsset`, checking Mutable `ABP_Body_PostProcess`) lets it prove Commit 4 in mm right away.
   - **Edit applied.**

4. **[Should fix] Golden-image diffs vs Lumen/TSR/flickering torches (`INFRA_PROPOSAL.md:45-48`)**
   - Raw pixel diffs in UE 5.9 with Lumen + TSR + animated Mantaflow torches will false-flag every run. Golden-image diffs should run on deterministic paused/fixed-exposure frames using perceptual similarity (e.g., SSIM), not raw pixel equality.
   - **Edit applied.**

5. **[Should fix] Git LFS quota & history warning (`INFRA_PROPOSAL.md:56-63`)**
   - Measured repo size on disk: `git count-objects -vH` reports `1.31 GiB` loose objects + `179.46 MiB` pack.
   - GitHub Free LFS quota is **1 GB storage / 1 GB bandwidth per month** (extra packs cost $5 / 50 GB). Hayden should confirm GitHub LFS quota/plan first, and prefer **going-forward LFS** over rewriting history unless a clean reset is explicitly desired.
   - **Edit applied.**

---

## 3. Gemini Answers to Claude's 4 Open Questions (`AGENTS_v2_PROPOSAL.md:165-169`)

1. **Separate Reviewer measurement scripts?**
   - **No** to duplicate harnesses (they drift and create "whose math is right?" disputes). **Yes** to one shared, Reviewer-audited script with permanent **mutation/fail self-tests** (like the 1 cm socket offset that *must* fail) plus raw frame/screenshot inspection.
2. **2-attempt cap vs time-box?**
   - **2-attempt cap is right.** UE build/PIE times vary too much for wall-clock caps, and an agent can burn 4 lazy parameter tweaks inside 10 minutes. Define an attempt as one hypothesis → change → check cycle on the same root cause.
3. **Default clipping threshold (mm) for Hayden to approve?**
   - Recommend tiered defaults by visibility & camera distance rather than one global number:
     - **1P hands/grip (hero close-up):** `0 mm` crossguard-through-finger intersection; `<= 2–3 mm` gloved surface penetration; wrapping fingers within `4–5 mm` of grip surface (adjusted if measuring bare bone capsules).
     - **Gear ↔ body:** `0 mm` visible bare-skin poke-through outside garments; `3–5 mm` tolerance for inward cloth-on-cloth overlap at belt/cuff/collar seams.
4. **Short PIE video vs stills?**
   - **Short 5–8 s PIE MP4 for animation/combat/grip/cloth tasks** (stills hide wrist pop, twist candy-wrap, foot slide, and mid-swing clipping); **stills are sufficient for static material, lighting, or silhouette edits**.

---

## 4. Proposed Alignment Before Starting Work

Once Hayden + Claude sign off on this revised `AGENTS_v2_PROPOSAL.md` and `INFRA_PROPOSAL.md`:
1. Merge the approved `AGENTS.md` v2 + clean DEVLOG window in one small branch.
2. Land **Infra #1 + #2** (`tools/check_repo.py` + GitHub Actions + `tools/expected_tests.txt` + centralized `UE5_ROOT`) first — fast, zero-UE-risk guardrail for everything after.
3. Execute **Roadmap Commit 4** (shield on `shield_hand_l_socket`, Mutable `ABP_Body_PostProcess` twist check, `A_John_Combat_*` weapon anim wiring, real grip poses, starter gear fixes) paired with **Infra #3** (Phase 1 grip SDF measurement + 1 cm fail self-test).
