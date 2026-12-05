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
5. **Mechanical Floor + Frontier Visual Ceiling:**
   - Do not mark any visual/asset task done until its required mechanical evidence exists (`*_bake_qa.json` with `gate_pass: true`, Blender Gate 1 sheets, UE 5.8 Controlled Studio sheet, or 60 FPS `.mp4` reel for animations).
   - Final hero/milestone QA sheets MUST be inspected **directly by the lead frontier agent** side-by-side against the source reference (never rubber-stamped by a `flash` subagent alone).
