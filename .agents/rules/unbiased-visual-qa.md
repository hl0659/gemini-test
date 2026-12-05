---
trigger: always_on
description: Enforces zero-bias Blind Adversarial Visual Critic QA, mandatory zoom-crop inspection, and fail-closed PIE handoffs across Ashen Spire.
---

# Ashen Spire — Unbiased Visual QA & Anti-Rationalization Gate (FAIL-CLOSED)

You are STRICTLY FORBIDDEN from asking the user to open Unreal Engine / PIE to review visual work, or presenting screenshots as "fixed" or "passing", until the **Unbiased Blind Critic Protocol** passes with **zero `BLOCKER` defects**.

## 1. Strict Separation of Author and Judge (Never Grade Your Own Fix)
- The agent that wrote the code, socket offsets, Blender script, shader, or cloth config has **confirmation bias** and is **banned** from being the sole judge of its own screenshots.
- Before ANY PIE handoff or "fixed" claim on characters, armor, weapons, grips, cloth, VFX, lighting, or animations, you MUST:
  1. Run `tools/pipeline/prep_visual_audit.py prep` to produce **neutral shot IDs (`SHOT_01..NN`)**, **SHA-256 pixel hashes**, and **high-res `2×` zoom crops** (plus **6–10 frame temporal strips** for anything simulated or animated: Chaos Cloth, Niagara VFX, skeletal motion).
  2. Spawn a **fresh, zero-context Blind Visual Critic subagent** (`Model: "inherit"`, read-only, fresh conversation every pass — NEVER reuse a prior critic conversation) following `.agents/skills/unbiased-visual-qa/SKILL.md`.
  3. Record the Blind Critic's JSON verdict and verify `tools/pipeline/prep_visual_audit.py verify` exits `0` (`PASS`, `blockers=0`, hashes match current PNGs).

## 2. Information Firewall (Zero Leading Prompts)
- When prompting the Blind Visual Critic, you MUST NEVER reveal:
  - What bug you tried to fix,
  - What math, offsets, cloth parameters, or Blender edits you changed,
  - Any claim that something "now fits", "is fixed", or "passed C++ tests",
  - Source filenames containing words like `Fixed`, `Good`, `Pass`, `Final`, or `V2` (pass ONLY `blind_critic_inputs.txt` neutral `SHOT_XX` paths).
- Pass ONLY the `SHOT_XX` image paths and a 1-line neutral subject label (e.g., `"Armored medieval knight in neutral studio lighting (3P and 1P camera views)"`).

## 3. Forced Pixel-Facts Before Verdict (Default-FAIL Stance)
- The Blind Critic must operate in **Default-FAIL / Adversarial Defect-Hunt mode**: assume the build is visually broken until the pixels prove otherwise.
- For EVERY shot, the Blind Critic must inspect BOTH the full frame AND its zoomed detail crops and state concrete pixel observations (grip air-gaps, interpenetration/clipping, strap-through-sleeve, cloth tenting/crumpling/jitter, 1P lens occlusion, 1P framing/cutoff %, jagged mesh seams, detached parts) BEFORE issuing `PASS` or `FAIL`.
- **Zero-Override Rule:** If the Blind Critic logs ANY `BLOCKER`, it is a **hard stop**. You are FORBIDDEN from rationalizing it away ("acceptable at gameplay distance", "mostly aligned", "slight overlap"), overriding the critic, or handing off to PIE. Fix the root cause, re-capture, re-run `prep`, and invoke a **brand-new** Blind Critic.

## 4. Multi-Frame Proof for Anything Simulated or Animated
- A single still frame is **NEVER** valid proof for Chaos Cloth, Niagara VFX, or character animation. Always inspect a multi-frame temporal strip (rest → motion/turn → settle) so cloth freakouts, tenting, jitter, clipping, or animation snaps cannot hide between frames.

## 5. Honest Escalation & Hard 2-Iteration Pivot Gate
- Never show the user a screenshot containing an obvious defect while claiming it works. Any screenshot shared in chat MUST state its exact Blind Critic status (`CLEAN` or `OPEN BLOCKER: <verbatim critic finding>`).
- If the **same `BLOCKER`** fails Blind Critic on **2 consecutive fix attempts**, STOP immediately. Do NOT invite the user to boot UE5 PIE. Present the failing zoomed crop + the Blind Critic's verbatim blocker list + concrete root-cause/approach options so the user can decide without wasting time in the Editor.
