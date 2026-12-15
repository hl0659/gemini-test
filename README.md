# Ashen Spire

**Ashen Spire** is a fantasy first-person action RPG set in a 100-floor tower—combining **SAO × Daggerfall** regional floor scale, grounded painterly fantasy art direction (bright sunlit highlands to grim vaults), and **Vermintide 2**-inspired first-person melee combat.

Built in **Unreal Engine 5.9** (C++ / GAS / PCG / World Partition / Nanite / Lumen / Mutable) with a **Blender 5.2 + Hybrid Asset Pipeline**. See `docs/DECISIONS.md` and `docs/ROADMAP.md` for current Milestone A scope.

---

## Core Pillars

- **First-Person Tactical Combat:** Weighty 4-vector melee & directional spellcasting (Left/Right Slash, Thrust, Overhead, Timed Parry/Ward-Parry, Feint, Kick, Dodge-Step) with directional hit reactions, posture breaks, and lethal ragdoll/dismemberment.
- **Sensory Mastery (10-Stat Model):** Dedicated `Sight`, `Hearing`, and `Perception` attributes unlock diegetic battlefield awareness—spyglass zoom, toggleable darkvision, subtle rim highlights, acoustic echo cues, and counter-windows (RNG dodge rolls: maybe / TBD).
- **Expedition Loop & Regional Floors:** Each floor is an isolated World Partition region combining editor-PCG overworlds, hand-authored POIs/towns, and runtime-stitched procedural labyrinths.
- **Vertical-Slice Combat First (Milestone A):** Prove first-person melee feel first with the base warrior kit (one-handed arming sword, kick, battle surge) against varied enemies before layering in specializations, shields, spells, and wider floor systems (`docs/DECISIONS.md`).

---

## Local Toolchain

| Tool | Verified Path / Version | Role |
|---|---|---|
| **Unreal Engine** | `UE 5.9` (via `$env:UE5_ROOT`) | Core engine (`GameplayAbilities`, `EnhancedInput`, `PCG`, `StateTree`, `Mutable`, Native `ModelContextProtocol` + `AllToolsets`) |
| **Blender** | `Blender 5.2` (via `$env:BLENDER_EXE`) | Parametric modular architecture, trim sheets, asset normalization gate & visual turnaround renders |
| **Visual Studio** | Visual Studio 18 Community | Native C++ compilation & debugging |
| **Target Hardware** | i9-13900K + RTX 4080 | Primary personal target (100–120+ FPS @ 1440p; scales cleanly to midrange PC) |

---

## Project Documentation (Doc Index)

This table is the only doc index. Agents maintain every doc; Hayden makes design calls in chat (`AGENTS.md` rule 10).
Deleted or superseded docs live in git history.

| Document | Purpose |
|---|---|
| [`AGENTS.md`](AGENTS.md) | The governing ruleset: roles, lanes and gates, honesty rules, evidence, cross-review, session start/end |
| [`CLAUDE.md`](CLAUDE.md) | Claude entry point (defers to `AGENTS.md`) |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Active milestone, Code and Art lane deliverables with owners (John edits it) |
| [`docs/DECISIONS.md`](docs/DECISIONS.md) | Every Hayden scope/design call, plus open questions |
| [`docs/DEVLOG.md`](docs/DEVLOG.md) | Last 3 sessions: what changed, checks run, not checked, next step |
| [`docs/devlog/`](docs/devlog/README.md) | Per-branch devlog entries for branches not yet on `main` |
| [`docs/DESIGN_BIBLE.md`](docs/DESIGN_BIBLE.md) | Active gameplay direction: core loop, first-person combat, deferred scope |
| [`docs/WORLD_BIBLE.md`](docs/WORLD_BIBLE.md) | World, lore, story spine, opening arc, premise constraints on systems |
| [`docs/vision/GAME_SYSTEMS_DESIGN.md`](docs/vision/GAME_SYSTEMS_DESIGN.md) | Frozen long-term systems vision (simulation, guilds, economy, 10-stat model, progression) — not the backlog |
| [`docs/ART_DIRECTION.md`](docs/ART_DIRECTION.md) | Visual targets, Floor 1 color/value, asset rules, quality gates, Meshy ledger |
| [`docs/CODEBASE_MAP.md`](docs/CODEBASE_MAP.md) | Index of code, content, tools, architecture rules and engine gotchas (verify against code) |
| [`docs/COOP_NET_CONTRACT.md`](docs/COOP_NET_CONTRACT.md) | Co-op networking audit: what is server-authoritative, replicated, cosmetic, or deferred to Milestone B |
| [`docs/REVIEW_BUILD.md`](docs/REVIEW_BUILD.md) | Review Build: writing the review hub manifest, packaging, the desktop shortcut |
| [`docs/ASSET_SOURCES.md`](docs/ASSET_SOURCES.md) | Rebuild source files that live outside git, and where |
| [`docs/research/`](docs/research/) | Enemy AI, dismemberment, and generation tooling research |
| [`docs/concept/`](docs/concept/) | Concept images used as visual references |
