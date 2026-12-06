# Ashen Spire — Living Design Bible

> **Status:** Living, playtest-driven document. Core pillars below guide active development, while exact class skills, balance numbers, and secondary systems stay flexible and evolve based on what actually feels fun in PIE. **Do not treat unapproved example skills or placeholder details as locked canon.**

**Core Identity:** Dark-fantasy first-person action RPG set inside a colossal 100-floor megastructure anchored by a massive central cylinder (**The Spire**), proven one vertical slice at a time. Primary pillars: **visceral first-person action with slight power fantasy, distinct weapon movesets, expressive Main + Subclass builds, systemic magic & martial traversal, and living first-person hand kinesthetics.**

---

## 0. World Image — The Megastructure & The Central Spire

> *Full working world, lore, Alter Ego arc, opening prologue, guild ecosystem, and magic/death rules live in [`docs/WORLD_BIBLE.md`](WORLD_BIBLE.md) (living & flexible).*

- **The 100-Floor Megastructure:** Planet-scale rectangular building sliced into **100 sprawling interior floors** (wide fantasy tonal spectrum from bright sunlit highlands to grim vaults; ceilings/skies vary wildly; no required continuity between consecutive floors). Beneath the grounded mythic surface lies a hidden **Reinforcement Learning Crucible** premise (never overt sci-fi on the surface; tracks deaths for a canon NG+ payoff).
- **The Central Spire & Sealed Spire Doors:** An immutable ancient cylinder weathered locally by each floor's biome, piercing floor-to-ceiling at the dead center of every floor. Conquered floors follow a radial risk gradient from Spire-ring towns; frontier floors huddle in expedition camps around the Spire. Floor-specific mysteries open each floor's **Spire Door**, hiding varied curated surprises (dungeon, boss, vault, twist) and unlocking ascent to `Floor N+1` plus Spire-to-Spire transit.
- **Travel, Dungeons & Systemic Verticality:**
  - **No ubiquitous fast-travel shrines** across a floor (preserving roads, caravans, and living economy; teleportation is rare player-only S-Rank/item).
  - **Outer-Floor World Dungeons (High-Volume Procedural):** Clean physical entrance facades streaming/transitioning into multi-story 3D procedural interiors; **Crystal Thresholds** reserved for special anomalies and earned dungeon-end "Underway" shortcuts to distant dungeons.
  - **Systemic Verticality (Magic + Martial):** Broad Morrowind-style permissiveness for magic mobility & martial traversal (rare diegetic wards only where justified).
  - **Death (No Gear Decay):** Wake where you last slept with temporary physical stat loss; reclaim your fragmented soul at the death site for an accelerated stat-recovery buff.

---

## 1. Core Gameplay Loop (Expedition Cycle)

1. **Prepare at a Settlement / Safe Shrine:** Select active Main Class + Subclass loadout (rest-point only), weapons/gear, and expedition goal.
2. **Venture Out:** Push into dangerous frontier spaces, corridors, dungeons, or landmarks.
3. **Explore & Fight:** Read monster packs, elites, and occasional rival climbers; weave weapon combos, blocks/parries, bashes, dodges, and active skills.
4. **Push or Return:** Core tension—push deeper at rising risk, or extract back to safety with accumulated gains.
5. **Grow & Advance:** Develop attributes, proficiencies, classes/subclasses, and settlement upgrades; challenge the floor's ascent.

---

## 2. First-Person Combat System (Vermintide Flow × Class Identity × AAA FP Kinesthetics)

- **Target Feel:** Weighty, visceral first-person action with a slight power fantasy—**far more engaging than *Skyrim*, closer to *Vermintide 2 / Darktide* physicality and weapon-moveset mastery**, built primarily for fighting **monsters and mixed packs** with tense tactical duels against occasional rival climbers (NOT a Mordhau directional scroll-wheel fencing simulator).
- **Data-Driven Branching Weapon Combo Graph (`UWeaponDataAsset`):**
  - Every weapon defines its own **Combo State Graph** of attack nodes (`FAshenComboNode`), each with explicit transition edges (`NextLightIndex`, `NextHeavyIndex`, or `-1` to reset back to neutral) plus cleave, stagger, armor-pierce, arc, reach, hitstop, and procedural sway weight.
  - Mixups are native per weapon: e.g., Weapon A may flow `Light → Heavy` or `Light → Light → Heavy` or `Push-Attack → Light → Heavy`, while Weapon B intentionally resets on `Light → Heavy` (`-1`).
- **Unified Core Inputs:**
  - `LMB` Tap: **Light Attack** (enters/advances the weapon's Light combo line).
  - `LMB` Hold: **Heavy / Charged Attack** (branches into a chained Heavy follow-up if the current node defines one, or resets to neutral Heavy).
  - `RMB`: **Block / Timed Parry** (or Class Off-Hand / Ward-Parry / Spell Channel).
  - `RMB + LMB` (or dedicated bind): **Push / Shield Bash** (shoves packs, breaks enemy guard) → optional **Push-Attack** entry node into the weapon's combo graph.
  - Responsive binds for **Sprint** (with weapon tuck), **Directional Dodge-Step**, and **Weapon Inspect (`H`)**.
- **4-Slot Active Skill Loadout (`Q`, `E`, `R`, `F`):**
  - **Slots 1 & 2 (`Q`, `E`):** Active skills from your **Main Class**.
  - **Slot 3 (`R`):** Selected active skill from your **Subclass**.
  - **Slot 4 (`F`):** Unique **Synergy / Combo Skill** unlocked by that specific Main + Subclass pairing.
  - *(Exact named skills for Knight and future classes remain TBD until explicitly designed and approved by the user.)*
- **First-Person Kinesthetics ("Life in the Hands" — *Black Ops Zombies* / *Vermintide* Bar):**
  - A reusable C++ procedural motion & spring rig layered underneath clean animations: weapon-weighted mouse-turn sway/inertia, breathing idle drift, walk/strafe banking, real sprint weapon tuck, jump lift, heavy landing dip, hitstop, and directional camera kick.
  - Authored personality touches (executed in Stage 2 Visual Polish): subtle idle fidgets (e.g., adjusting shield comfort on the left arm, shifting sword grip) and smooth weapon inspects (`H`, e.g., clean sword twirl).
- **Impact & Lethality:**
  - Crisp hitstop, directional camera kick, stagger/posture breaks, punchy foley audio, and lethal ragdoll/dismemberment.
- **Enemy Families (Monsters First, Rival Climbers Sprinkled In):**
  - *Pack Monsters / Swarmers & Predators:* Pressure spacing, lunges, flanking—rewarding cleave, push/bash, and dodge footwork.
  - *Armored Beasts / Brutes & Elites:* High poise/armor—rewarding charged heavies, weak-point positioning, and class skills.
  - *Humanoids / Rival Climbers:* Occasional high-tension arena/world encounters—timed parries, guard breaks, dodging telegraphed combos, and clashing skills.
  - *Unusual Creatures (Future):* Unique interaction or elemental counters.

---

## 3. Core Attributes & Sensory Identity (10-Stat Model — Flexible)

All 10 attributes live in `UAshenAttributeSet`. Specialization is allowed to feel genuinely strong—no artificial fake enemy level-scaling. Exact formulas and sensory mechanics remain playtest-driven.

| Domain | Stat | Mechanical Role (Working Direction) |
|---|---|---|
| **Physical** | `Strength` | Physical force, heavy weapon impact, stagger/poise damage, carry weight. |
| | `Agility` | Whole-body footwork: sprint, dodge-step distance/recovery, jump/evasion. |
| | `Dexterity` | Fine hand speed: swing fluidity, flurry cadence, bow/cast hand-weaving. |
| | `Vitality` | Health pool, injury/bleed resistance, poise resilience, HP regen scaling. |
| | `Endurance` | Stamina pool, stamina regen, armor encumbrance, sustained blocking/bashing. |
| **Mental** | `Intelligence` | Spell complexity, arcane power, mana capacity. |
| | `Willpower` | Concentration under pressure, cast-poise, resistance to mental disruption. |
| **Sensory** | `Sight` | Optical zoom, toggleable darkvision, subtle diegetic weak-point/concealed-foe cues. |
| | `Hearing` | Driven by real sound emission: acoustic echo cues / proximity awareness. |
| | `Perception` | Extended parry windows, unseen-threat danger sense, deterministic counterplay (no RNG dodge rolls). |

---

## 4. Three-Track Systemic Progression (Working Direction)

1. **Core Attributes + Milestones + Capstones:** Earned via deeds, milestones, kills and training (dummy training is allowed); exact breakpoints and capstones stay flexible until playtested.
2. **Main Class + Subclass + Combo Fusions & Unified Magic:**
   - **Signature Hook (Lethal Soul Absorption):** New classes are acquired strictly by **killing rival climbers** and absorbing the class-bearing shard of their soul via the Multi-Class Relic (never via friendly sparring); active class loadouts swap at safe rest points.
   - Main Class drives Slots 1–2 (`Q`/`E`) and core framework; Subclass supplies Slot 3 (`R`) + passives; specific pairings unlock Slot 4 (`F`) unique Combo/Fusion skills (and fused archetypes over time).
   - **Unified Spellcrafting & Archetype Casters:** Pure Martials aren't wired for spells; Caster archetypes (e.g., *Pure Mage*, *Battlemage*) govern body wiring, Channel-to-Cast spell slots (`Q`/`E`/`R` + `LMB`/`RMB`/gestures), and multi-effect spellcrafting complexity. Every Essence scales `D → S` through teachers, guilds, and biome breakthroughs (S-Rank via deep exploration or elite climber trade); Delivery Shapes scale with overall Spellcasting proficiency.
3. **Shared Weapon & Action Proficiencies:** Competence with weapon types carries across class switches.

---

## 5. Deferred Until Post-Vertical-Slice

- Crime, theft, witness detection, evidence, bounties, and legal systems.
- Deeper settlement civilization & economy simulation (1 safe hub / 1 visible upgrade first).
- Floors 2–100 (prove the core loop and Floor 1 toolkit first).
