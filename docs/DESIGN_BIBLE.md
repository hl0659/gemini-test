# Ashen Spire — Living Design Bible

> **Status:** Living, playtest-driven document for **active gameplay direction**. **Only the Core Identity sentence below is locked.** Every section beneath it is **working direction — not a hard constraint**. Hayden's calls: `docs/DECISIONS.md`.

**Core Identity:** Fantasy first-person action RPG set inside a colossal 100-floor megastructure anchored by a massive central cylinder (**The Spire**), proven one vertical slice at a time. Tone varies across floors (bright sunlit highlands to grim vaults — do not default everything to grimdark). Primary pillars: **visceral first-person action with slight power fantasy, distinct weapon movesets, expressive Main + Subclass builds, systemic magic & martial traversal, and living first-person hand kinesthetics.**

---

## 0. World

World, floors, Spire Doors, travel, dungeons, death rules and lore: `docs/WORLD_BIBLE.md`.

---

## 1. Core Gameplay Loop (Expedition Cycle)

1. **Prepare at a Settlement / Safe Shrine:** Select active Main Class + Subclass loadout (rest-point only), weapons/gear, and expedition goal.
2. **Venture Out:** Push into dangerous frontier spaces, corridors, dungeons, or landmarks.
3. **Explore & Fight:** Read monster packs, elites, and occasional rival climbers; weave weapon combos, blocks/parries, bashes, dodges, and active skills.
4. **Return & Recover:** Extract back to safety when ready (the "push deeper or go home" extraction tension was dropped per `docs/DECISIONS.md`).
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
  - `RMB + LMB` (or dedicated bind): **Push / Off-Hand Bash** (shoves packs, breaks enemy guard; shields are Knight-only per `docs/DECISIONS.md`) → optional **Push-Attack** entry node into the weapon's combo graph.
  - Responsive binds for **Sprint** (with weapon tuck), **Directional Dodge-Step**, and **Weapon Inspect (`H`)**.
- **4-Slot Active Skill Loadout (`Q`, `E`, `R`, `F`):**
  - **Slots 1 & 2 (`Q`, `E`):** Active skills from your **Main Class**.
  - **Slot 3 (`R`):** Selected active skill from your **Subclass**.
  - **Slot 4 (`F`):** Unique **Synergy / Combo Skill** unlocked by that specific Main + Subclass pairing.
  - *(Exact named skills for Knight and future classes remain TBD until explicitly designed and approved by the user.)*
- **First-Person Kinesthetics ("Life in the Hands" — *Black Ops Zombies* / *Vermintide* Bar):**
  - A reusable C++ procedural motion & spring rig layered underneath clean animations: weapon-weighted mouse-turn sway/inertia, breathing idle drift, walk/strafe banking, real sprint weapon tuck, jump lift, heavy landing dip, hitstop, and directional camera kick.
  - Authored personality touches (later polish): subtle idle fidgets (e.g., shifting sword grip) and smooth weapon inspects (`H`, e.g., clean sword twirl).
- **Impact & Lethality:**
  - Crisp hitstop, directional camera kick, stagger/posture breaks, punchy foley audio, and lethal ragdoll/dismemberment.
- **Enemy Families (Monsters First, Rival Climbers Sprinkled In):**
  - *Pack Monsters / Swarmers & Predators:* Pressure spacing, lunges, flanking—rewarding cleave, push/bash, and dodge footwork.
  - *Armored Beasts / Brutes & Elites:* High poise/armor—rewarding charged heavies, weak-point positioning, and class skills.
  - *Humanoids / Rival Climbers:* Occasional high-tension arena/world encounters—timed parries, guard breaks, dodging telegraphed combos, and clashing skills.
  - *Unusual Creatures (Future):* Unique interaction or elemental counters.

---

## 3–4. Attributes & Progression

The 10-stat model and three-track progression are long-term vision: `docs/vision/GAME_SYSTEMS_DESIGN.md` "Core attributes and progression".

---

## 5. Deferred Until Post-Vertical-Slice

- Crime, theft, witness detection, evidence, bounties, and legal systems.
- Deeper settlement civilization & economy simulation (1 safe hub / 1 visible upgrade first).
- Floors 2–100 (prove the core loop and Floor 1 toolkit first).
