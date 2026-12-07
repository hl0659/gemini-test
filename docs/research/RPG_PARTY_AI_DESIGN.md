# RPG Party AI Design — Ashen Spire (Gemini + Claude Joint Pass)

> Design doc for Task 6 (`a2/combat-director`), building on `docs/research/ENEMY_AI_RESEARCH.md`.
> Status: Design proposal (`Unverified` in PIE — not wired into `AAshenAIController` yet). Target: server-authoritative co-op (`AGENTS.md` Rule 11).

## 1. Core Goal: "Fighting an Actual RPG Party" in First Person
First-person melee gives the player roughly a **90° view cone** (`±45°`). Uncoordinated mobs either conga-line in front or blindside from behind with zero readability. An RPG party feels smart because **roles create spatial dilemmas you can read and counter**:

| Role (`FGameplayTag`) | Spatial Anchor | Primary Job | Counterplay |
|---|---|---|---|
| **Frontliner / Tank** (`AI.Role.Frontliner`) | **Front** slots (`±35°`, ~175 cm) | Hold player's gaze; body-block line from player to friendly backline; **peel** when a caster is rushed; absorb light-spam via poise budget. | Kick (`[Q]`), Heavy sweep, Parry → Riposte, or sidestep lunge to break formation. |
| **Skirmisher / Flanker** (`AI.Role.Skirmisher`) | **Flank** slots (`60–110°`, ~210 cm) | Circle perimeter; punish **openings** (player in Recovery, kicking, casting, or staggered by Frontliner); hit-and-run release after 1 strike. | Pivot/footwork to keep in view, shove/Push, or listen for off-screen directional audio tell. |
| **Ranged / Caster** (`AI.Role.Ranged`) | **Ranged** slots (`700–1300 cm`) | Hold clear LOS lane *past* frontliners; pressure player to close distance; when rushed (`<400 cm`), **kite toward nearest Frontliner** and flag *Rushed*. | Break LOS with pillars, rush caster before Frontliner peels, reflect/interrupt cast. |
| **Support / Enabler** (`AI.Role.Support`) | **Ranged** slots (`700–1300 cm`) | Spend Special tokens on wards, heals, or **zoning** (fire/frost patch on player's open flank to herd them back into Frontliner). | Focus-fire interrupt; bait zone on edge of room. |

### 1P Readability & Anti-Annoyance Rules
- **Off-screen tax:** Any attack starting outside the player's `±45°` view cone requires an explicit directional audio tell + extra windup (`+0.15 s` placeholder), or the director denies the token (`OffScreenNoTell`).
- **Smooth ring anchor:** Target ring yaw follows player camera yaw with a `20°` deadband and `≤90°/s` slew cap so head turns do not make the whole pack sprint in circles.
- **Hysteresis & trace budget:** Agents keep their current slot unless a new slot scores `≥25%` better; LOS lane checks run on events or every `0.5 s`, never per tick.

## 2. Role Synergies (Server-Owned Expiring Squad Events)
Instead of a heavy generic blackboard, each squad owns a tiny list of **expiring server events** (`FAshenSquadEvent`, TTL ~1.2–2.0 s) that bias slot/token priority **without ever bypassing concurrency cap `K`**:
- **Peel Mandate (`RushedBackliner`):** Player closes `<400 cm` on Ranged/Support → caster kites *toward* nearest Frontliner; Frontliner gets priority for the intercept Front slot + next Heavy shove/charge token.
- **Opening Window (`TargetOpened`):** Frontliner lands Guard-Break/Stagger/Knockdown, or Support lands Chill/Zone → `1.2 s` priority boost moves Skirmisher to front of the token queue (still gated by `K` and `0.35 s` start gap).
- **Readable Barks (Cosmetic Multicast):** Squad events trigger client-cosmetic vocal/subtitle callouts (*"Protect the mage!"*, *"He's open!"*, *"Pinch him!"*) so players can read and counter team play (`AGENTS.md` Rule 11).

## 3. Goblin Packs vs. Rival Climber Squads (One Director, Two Policies)
Both encounter types share `UAshenCombatDirectorSubsystem` and `UAshenEnemyArchetype` (configured by DataAssets, not divergent code paths):

| Dimension | Goblin Pack (8–12 horde) | Rival Climber Squad (2–4 elites) |
|---|---|---|
| **Token Policy** | `PerTargetPool`: strict per-player caps (`K=2` total, `H=1` heavy, `S=1` special; `H, S ≤ K`) | `SquadBudget`: squad-owned role budget (e.g., `K=2` melee/all, `H=1`, `S=1`) that **sequences** attacks cleanly |
| **Attack-Start Gap** | `≥0.35 s` per player | `≥0.35 s` default (data-driven `ComboGapSec` option for scripted tank→rogue follow-ups) |
| **Example Roster** | 3–4 Spear/Shield Frontliners + 3–4 Darting Flankers + 2–3 Slingers/Shamans | 1 Knight (Frontliner/Peel) + 1 Duelist/Rogue (Skirmisher) + 1 Pyromancer/Cleric (Ranged/Support) |
| **Group Behavior** | **Morale:** bold in numbers; breaks and flees/regroups when leader dies & pack thins | **Coordinated Callouts:** Peel, Focus, Pincer, Crossfire; real gear matching player equipment |

> **Reconciling `ENEMY_AI_RESEARCH.md`:** Earlier research §3 proposed `bUsesDirectorTokens=false` for Rivals and `1/2/3` token *costs* from one pool. Joint review changed both: (1) uncapped 3v1 rivals in 1P become an unreadable pile-on — a `SquadBudget` sequences them like a real party; (2) separate `Light/Heavy/Special` pools capped under total `K` (`active ≤ K`, `heavy ≤ H`, `special ≤ S`) avoids conflating attacker count with point cost. Both are flagged below for Hayden.

## 4. Server-Only C++ Foundation (Implemented in `a2/combat-director`)
- **`UAshenEnemyArchetype` (`UPrimaryDataAsset`):** Phase 3 target DataAsset for AI role metadata (`RoleTag` `AI.Role.*` only — no duplicate enum), `PreferredSlot`, `PreferredSpacingMin/MaxCm`, `ReactionDelayMin/MaxSec` (`ClampMin=0.15`), `Courage`, `FAshenPoisePolicy`, and tag-referenced `Attacks` (`AttackTag`, `TokenKind`, range/cone/cooldown, `bRequiresOpening`). Enforced by `Validate()` + `IsDataValid()`. *Note: not wired into legacy AI yet; `FAshenDuelWaveConfig` still owns live flinch/reaction/cooldown fields until Phase 3 wiring deletes the legacy copies.*
- **`UAshenCombatDirectorSubsystem` (`UTickableWorldSubsystem`, server-only):**
  - **Authority:** Game/PIE worlds only; if `NM_Client`, logs `UE_LOG(LogAshenCombat, Error, ...)` and denies all requests (Fail Loudly). Zero RNG inside director.
  - **Generic Target Keys:** Rings keyed by `TObjectKey<AActor>` (works for co-op multi-player AND future Rival-vs-Goblin encounters).
  - **Token Lifecycle:** Held from **Windup → Active** (released on Recovery so `K` is not wasted on finished swings). Auto-expired if held `> MaxTokenLeaseSec` (`≤3.0 s`, logged at `Verbose` + increments `ExpiredTokenLeases`). `OffScreenExtraWindupSec` is exposed in tuning for calling AI to apply when `bHasOffScreenTell=true`.
  - **Slots & Fairness:** `Front` (`±35°`) / `Flank` (`±85°+`) / `Ranged` (`±45°`, `900 cm`) / `Wait` (`380 cm` + overflow) with `SlotLeaseTimeoutSec ≤ 3.0 s` (slot-switch hysteresis & `ComboGapSec` deferred to Phase 3 wiring). Strict lexicographic priority (SquadEvent priority tier first, then active oldest-waiter) prevents livelock and starvation; stale wait timestamps reset when an agent stops requesting past `WaiterActiveWindowSec`.
  - **Timing Math Note:** With 12 agents, `K=2`, and ~1.5 s attacks, average token wait is ~9 s — so the `≤3.0 s` anti-stall invariant strictly governs **token/slot lease expiry and navigation/slot progress**, not token queue wait time.

## 5. Open Design Questions for Hayden (Record Answers in `docs/DECISIONS.md`)
1. **Rival squads:** Use `SquadBudget` sequencing (recommended) or truly uncapped (`ENEMY_AI_RESEARCH.md` §3)?
2. **Off-screen attacks:** Never / allowed with directional audio tell + `+0.15 s` windup (recommended) / Rivals only? Should the director or calling AI enforce the extra windup?
3. **Opening Window synergy:** Moves Skirmisher to front of token queue under `K` (recommended) or allowed to bypass `K` by +1?
4. **Ring anchor yaw:** Slow-follow player camera (`20°` deadband, `90°/s` cap, recommended) or world-fixed (turning exposes your back)?
5. **Co-op pressure scaling:** Independent `K/H/S` per player (2 players = 2× pressure, current foundation) or shared encounter budget split across players?
6. **Archetype ownership, barks & tuning:** Confirm `UAshenEnemyArchetype` takes ownership of poise/reaction/cooldown from `FAshenDuelWaveConfig` when wired (deleting legacy copies); confirm audible/subtitled Rival callouts, goblin morale flee vs regroup, and placeholder tuning (`K=2, H=1, S=1, gap=0.35 s, lease=3.0 s, opening=1.2 s`).
