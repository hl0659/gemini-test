---
trigger: always_on
description: Enforces Asset Manifest Lock, shared Player/Rival gear, small visual contracts, and direct frontier visual sign-off across Ashen Spire.
---

# Ashen Spire — Asset & Visual Production Guardrails

1. **Asset Manifest Lock (Zero Unapproved Assets):**
   - Never create, sculpt, script, recolor, or import *any* player-visible 3D mesh, armor piece, helm, weapon, prop, or character variant—whether paid (Meshy) or free (Forma, Blender, Material Instance recolor, Fab)—unless it is explicitly named and approved by the user for the active contract.
2. **Shared Player / Rival Gear Rule:**
   - Rival Climbers may only wear/wield real shared Gear Assets designed to also be usable by the player. Never fabricate throwaway enemy-only hats, masks, or armor hacks.
3. **Hard Tool Boundary:**
   - `Forma-Pipe` is strictly for crisp geometric hard-surface assets (blades, shields/hardware, modular architecture, simple furniture). Never use Forma CSG for draped cloth, organic hoods, sculpted helmets, or creatures.
4. **Shrink the Unit of Work (1-Asset Golden Gate):**
   - Never batch 3–5 hero assets in one session before **one** asset passes the mechanical + visual gates and receives user sign-off.
5. **Mechanical Floor + Unbiased Blind Visual Ceiling:**
   - Do not mark any visual/asset task done until its required mechanical evidence exists (`*_bake_qa.json` with `gate_pass: true`, Blender Gate 1 sheets, UE 5.9 Controlled Studio sheet, or 60 FPS `.mp4` reel for animations).
   - Final hero/milestone QA sheets, character/1P/cloth captures, and dense 8–10 FPS animation strips MUST pass the **Blind Adversarial Visual Critic** protocol (`.agents/rules/unbiased-visual-qa.md` + `tools/pipeline/prep_visual_audit.py verify` exiting `0` with `blockers=0`) before presenting them as fixed or asking the user to inspect PIE. Never rubber-stamp from JSON metrics, FPS counts, a `flash` subagent, or the coding author's own biased review.
6. **Mandatory Pre-Handoff Animation & Visual Human-Sanity Gate (Fail-Closed):**
   - **Never rely on `read_file` on `.mp4` alone** (video reading only samples ~1 FPS and hides mid-swing flips, wrong moves, and jitter). Before presenting ANY animation pass, extract and directly inspect an **8–10 FPS dense contact sheet** (`ffmpeg -vf fps=8,tile=...`) of EVERY rendered UE 5.9 `.mp4` clip and verify ALL five checks across every frame:
     1. **Natural Human Weight & Martial Posture:** Poses must look like a real armored human (upright/grounded or shoulder-rested/low-ready holds in idle — never crab-squats, frozen statues, or bayonet/flagpole holds).
     2. **Zero Weapon Clipping, Snapping, or Wrong Aim:** Weapons and shields must never clip through shoulders, helmets, or torsos, must never flip 180° mid-swing, and must match the named move (a Thrust must actually thrust straight forward — never a shield bash or chop).
     3. **Facing & Travel Alignment:** Locomotion and attacks must face and travel cleanly along the combat forward axis (never lunging 90° sideways or throwing arms backward).
     4. **Anatomical Integrity & Seamless Loops:** No collapsed/knocked knees, tightrope crossover walks, broken wrists, shoulder pinching, floating feet, or teleport pops on loop boundaries.
     5. **Fail-Closed Gate:** If ANY check fails on ANY frame of the dense 8-FPS grid, do NOT present the result as passing or ready for PIE — diagnose the root cause and fix it first.
7. **Zero Band-Aids & One Repeatable Pipeline Only (No Per-Asset Script Sprawl):**
   - **Never band-aid bad source assets in code:** Do not stack per-item vertex hacks, magic-number warp constants (`if is_gloves:`), ad-hoc ClipHull patches, or socket workarounds to salvage a mismatched third-party rig or broken mesh. If a source asset fights the canonical `Ashen_MasterMale_Mannequin.blend` contract or seam rules, fix the asset cleanly at its source or replace it.
   - **One data-driven pipeline, never 1-off scripts per item:** Never create new `conform_<item>.py` or `ue5_import_<item>.py` scripts for individual gear pieces. Every armor piece must onboard through **one** parameterized Master-Mannequin Blender pipeline + **one** UE 5.9 `DT_AshenGear` sync pipeline driven declaratively by `Config/Equipment/GearCatalog.json` and `tools/pipeline/socket_contract.json`.
   - **Prune dead scripts immediately:** Delete abandoned or experimental asset scripts as soon as a path is rejected so `tools/` stays lean and canonical.
