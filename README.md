# Ashen Spire

**Ashen Spire** is a fantasy first-person action RPG set in a 100-floor tower—combining **SAO × Daggerfall** regional floor scale, grounded painterly fantasy art direction (bright sunlit highlands to grim vaults), and **Vermintide 2**-inspired first-person melee combat.

Built in **Unreal Engine 5.9** (C++ / GAS / PCG / World Partition / Nanite / Lumen / Mutable) with a **Blender 5.2 + Hybrid Asset Pipeline**. See `docs/SCOPE_DECISIONS.md` and `docs/ROADMAP.md` for current Milestone A scope.

---

## Core Pillars

- **First-Person Tactical Combat:** Weighty 4-vector melee & directional spellcasting (Left/Right Slash, Thrust, Overhead, Timed Parry/Ward-Parry, Feint, Kick, Dodge-Step) with directional hit reactions, posture breaks, and lethal ragdoll/dismemberment.
- **Sensory Mastery (10-Stat Model):** Dedicated `Sight`, `Hearing`, and `Perception` attributes unlock diegetic battlefield awareness—spyglass zoom, toggleable darkvision, subtle rim highlights, acoustic echo cues, and counter-windows (RNG dodge rolls: maybe / TBD).
- **Expedition Loop & Regional Floors:** Each floor is an isolated World Partition region combining editor-PCG overworlds, hand-authored POIs/towns, and runtime-stitched procedural labyrinths.
- **Knight-First Gauntlet Development:** Prove core look-dev, combat feel, and enemy families with **Knight** first; every subsequent class (*Duelist, Thief, Elementalist, Mystic*, plus fused archetypes) graduates through a dedicated **Combat Gauntlet** test map.

---

## Local Toolchain

| Tool | Verified Path / Version | Role |
|---|---|---|
| **Unreal Engine** | `UE 5.9` (via `$env:UE5_ROOT`) | Core engine (`GameplayAbilities`, `EnhancedInput`, `PCG`, `StateTree`, `Mutable`, Native `ModelContextProtocol` + `AllToolsets`) |
| **Blender** | `Blender 5.2` (via `$env:BLENDER_EXE`) | Parametric modular architecture, trim sheets, asset normalization gate & visual turnaround renders |
| **Visual Studio** | `C:\Program Files\Microsoft Visual Studio\18\Community` | Native C++ compilation & debugging |
| **Target Hardware** | i9-13900K + RTX 4080 | Primary personal target (100–120+ FPS @ 1440p; scales cleanly to midrange PC) |

---

## Project Documentation (Source of Truth)

All architecture, design decisions, asset standards, and live progress are tracked directly in Git under `docs/`:

| Document | Purpose |
|---|---|
| [`AGENTS.md`](AGENTS.md) | Session handoff checklist & non-negotiable engineering guardrails |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Active milestone tracker and task checklist |
| [`docs/DEVLOG.md`](docs/DEVLOG.md) | Chronological build log, verification notes, and exact next step |
| [`docs/TECH_BLUEPRINT.md`](docs/TECH_BLUEPRINT.md) | UE 5.8 plugins, C++ module layout (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`), and performance rules |
| [`docs/DESIGN_BIBLE.md`](docs/DESIGN_BIBLE.md) | Distilled combat rules, 10-stat/sensory spec, 3-track progression, and deferred scope |
| [`docs/ASSET_SPEC.md`](docs/ASSET_SPEC.md) | *Elden Ring × Dishonored* art rules, UE5 scale/pivot/Nanite standards, Normalization Gate, and Meshy token ledger |
