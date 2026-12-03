# Ashen Spire — Distilled Design Bible

**Core Identity:** Dark-fantasy first-person action RPG set in a 100-floor tower. Each floor is a massive frontier region (towns, wilderness, labyrinths, landmarks). Primary pillar: **high-mastery first-person combat diversity & sensory build identity.**

---

## 1. Core Gameplay Loop (Expedition Cycle)

1. **Prepare at a Settlement:** Select active class loadout (rest-point only), gear, supplies, and expedition goal.
2. **Venture Out:** Cross frontier wilderness toward POIs, dungeons, or the ascent labyrinth.
3. **Explore & Fight:** Read enemy families, master spacing/parries/senses, gather loot and deeds.
4. **Push or Return:** Core tension—push deeper at rising risk, or extract with accumulated gains.
5. **Grow & Advance:** Develop attributes, masteries, and settlement upgrades; challenge the floor's ascent.

---

## 2. First-Person Combat System

- **Target Feel:** Weighty, grounded tactical duels (**Vermintide physicality + Mordhau directional depth**, adapted cleanly for PvE + monsters—standard hit-reacts + posture breaks + lethal ragdoll/dismemberment, not horde wave-mowing).
- **4-Vector Unified Input Model:**
  - `LMB`: **Slash** (auto-alternates Left/Right in combos; optional subtle mouse-nudge forces Left or Right; hold = Heavy/Charged).
  - `Scroll Up / Thumb 1`: **Thrust** (piercing attack / piercing spell lance).
  - `Scroll Down / Thumb 2`: **Overhead** (armor-cracking chop / overhead spell slam).
  - `RMB`: **Block / Timed Parry** (or **Timed Ward-Parry** for Mages: tap to deflect/counter, hold to guard at stamina/mana drain).
  - Dedicated responsive binds for **Feint/Cancel**, **Kick/Push (guard break)**, and **Dodge-Step**.
- **Per-Weapon Cadence:** Driven by `UWeaponDataAsset`. Greatswords play deliberate heavy arcs; Dual Daggers / Pugilist auto-chain rapid `Dexterity`-scaled flurries on `LMB` while preserving intentional directional overrides.
- **Enemy Families & Combat Languages:**
  - *Humanoids / Climbers:* Directional reads, weapon clashes/chambers, parries, feints, guard pressure.
  - *Predators:* Bait lunges, dodge-step, punish recovery.
  - *Armored Beasts:* Positioning, overhead armor-cracks, thrusting exposed weak points.
  - *Unusual (e.g., Slimes):* Unique interaction rules / elemental or tool counters.

---

## 3. Core Attributes & Sensory Mastery (10-Stat Model)

All 10 attributes live in `UAshenAttributeSet`. Extreme specialization is intentionally allowed to feel **godlike**—zero fake enemy level-scaling. Counterplay comes from elite foes, higher floors, and opposing specialized builds.

| Domain | Stat | Mechanical Role |
|---|---|---|
| **Physical** | `Strength` | Physical force, heavy weapon handling, poise damage, grappling, carry weight. |
| | `Agility` | Whole-body footwork: sprint, dodge-step distance/recovery, jump/climb, evasion. |
| | `Dexterity` | Fine hand speed: swing fluidity, flurry cadence, feint speed, bow/cast hand-weaving. |
| | `Vitality` | Health pool, injury/bleed resistance, poise resilience, HP regeneration scaling. |
| | `Endurance` | Stamina pool, stamina regeneration, armor encumbrance, sustained blocking/exertion. |
| **Mental** | `Intelligence` | Spell complexity, arcane power, mana capacity. |
| | `Willpower` | Concentration under pressure, cast-poise, resistance to fear/mental disruption. |
| **Sensory** | `Sight` | Optical spyglass zoom, toggleable *Dishonored*-style darkvision, subtle diegetic weak-point/concealed-foe rim highlights. |
| | `Hearing` | Driven by real sound emission: 3D acoustic echo rings through walls and/or toggleable diegetic proximity radar (weight/stealth-scaled). |
| | `Perception` | Extended parry/clash windows, directional danger-sense sting + micro-slowdown on unseen threats, and **deterministic** stamina/cooldown Reflexive Counter-Step vs. ambushes (no RNG dodge chance; beaten only by superior attacker Stealth). |

---

## 4. Three-Track Systemic Progression

1. **Core Attributes + Milestone Breakpoints + Iconic Capstones:**
   - Earned via **systemic milestones, major deeds, and climber kills** (no mindless dummy-grinding, no 200 hand-scripted trial quests).
   - Each stat grants ~3 qualitative milestone breakpoints automatically.
   - A small, curated set of **Capstone Synergies** (e.g., *Paragon of Physical Will* = `Vitality + Endurance` → massive physical stamina & regen capable of literally out-healing low-tier floor damage).
2. **Class & Subclass Mastery:**
   - **Signature Hook:** New classes are acquired by **killing another climber** who holds that class; active class loadouts are swapped only at safe rest points.
   - Main class defines combat framework & signature abilities; subclass adds passives/utility or unlocks select fused archetypes (e.g., *Knight + Thief = Bar Brawler*, *Knight + Cleric = Paladin*).
   - **Development Order:** Prove **Knight** completely first, then add classes one-by-one through the **Combat Gauntlet** (*Duelist, Thief, Elementalist, Mystic*, etc.).
3. **Shared Weapon & Action Proficiencies:**
   - Skill-by-use competence (e.g., Longsword mastery) carries across class switches so switching from Knight to Duelist retains hard-won weapon skill.

---

## 5. Deferred Until Post-Vertical-Slice

- Crime, theft, witness detection, evidence, bounties, and legal systems (deferred from prototype).
- Full civilization/housing economy simulation (1 settlement with 1 visible upgrade in Floor 1 first).
- Floors 2–100 (prove Floor 1 toolkit & gameplay loop first).
