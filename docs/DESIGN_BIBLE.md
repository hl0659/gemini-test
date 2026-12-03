# Ashen Spire — Living Design Bible

> **Status:** Living, playtest-driven document. Core pillars below guide active development, while exact class skills, balance numbers, and secondary systems stay flexible and evolve based on what actually feels fun in PIE. **Do not treat unapproved example skills or placeholder details as locked canon.**

**Core Identity:** Dark-fantasy first-person action RPG set in a multi-floor tower (long-term vision: 100 floors, proven one vertical slice at a time). Primary pillar: **visceral first-person action with slight power fantasy, distinct weapon movesets, expressive Main + Subclass builds, and living first-person hand kinesthetics.**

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

1. **Core Attributes + Milestones + Capstones:** Earned via deeds, milestones, and kills (no dummy-grinding); exact breakpoints and capstones stay flexible until playtested.
2. **Main Class + Subclass + Combo Fusions:**
   - **Signature Hook:** New classes are acquired by **defeating rival climbers** who hold them; active class loadouts swap at safe rest points.
   - Main Class drives Slots 1–2 (`Q`/`E`) and core framework; Subclass supplies Slot 3 (`R`) + passives; specific pairings unlock Slot 4 (`F`) unique Combo/Fusion skills (and fused archetypes over time).
3. **Shared Weapon & Action Proficiencies:** Competence with weapon types carries across class switches.

---

## 5. Deferred Until Post-Vertical-Slice

- Crime, theft, witness detection, evidence, bounties, and legal systems.
- Deeper settlement civilization & economy simulation (1 safe hub / 1 visible upgrade first).
- Floors 2–100 (prove the core loop and Floor 1 toolkit first).
