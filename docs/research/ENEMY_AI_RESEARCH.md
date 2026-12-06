# Enemy AI Research and Overhaul Plan (Goblin Packs, then Rival Climbers)

> Status: research and audit only. No code changed. Written 2026-12-06.
> Scope: `Source/AshenCombat` AI as of commit 3 of the reset (see `docs/ROADMAP.md`).
> Rule from `AGENTS.md`: logic tests prove logic only. Whether the AI *feels* good is decided by the owner in live PIE.
> Source notes: several primary hosts (Fatshark forums, Valve's Steam CDN, gamedeveloper.com) could not be fetched from this sandbox. Claims from those sources come from search-result summaries and are marked **[UNVERIFIED]** where I could not read the primary text myself.

---

## Part 1: Audit of the current AI

### 1.1 What exists

| Piece | File | What it is |
|---|---|---|
| Brain | `Private/AshenAIController.cpp` (722 lines) | One hand-written state machine in `Tick()` (`:340-722`), 7 states (`Idle, Approach, CircleAndSpace, Attacking, GuardBlock, RangedCast, RetreatRecover`, `AshenAIController.h:16-26`). |
| StateTree | `AshenAIController.cpp:19-23` | A `UStateTreeAIComponent` is created with `SetStartLogicAutomatically(false)` and never started or given an asset. Dead weight. |
| Tuning | `AshenDuelWaveDataAsset.h:13-120`, `.cpp:10-145` | `FAshenDuelWaveConfig`, a duel-gauntlet struct that mixes stats, AI knobs and visuals (tints, helm). It is reused for every monster role in `AshenEnemyCharacter.cpp:911-1127`. |
| Body | `AshenEnemyCharacter.cpp` (1973 lines) | Roles, asset loading, animation driving, root motion, knockdown ragdoll, dismemberment, ember cast, parry glint. All in one class. |
| Combat | `AshenCombatComponent.cpp` | A shared timer-driven phase machine (`Windup → Active → Recovery`), used by both the player and the enemies. |
| Tests | `Tests/AshenCombatTests.cpp:536-700` (`AshenCombat.AI.CombosFeintsAndReactiveBlock`), `:1213` (elevation guard) | These check that states and events *happen*. They do not check timing quality, fairness or group behaviour. |

There are no goblins. The closest role is `PackSwarmer` (the Ash Hound, `AshenEnemyCharacter.cpp:919-956`). It is a quadruped that uses the humanoid sword-and-shield attack vectors (`AshenAIController.cpp:297-307`).

### 1.2 Diagnosis: why it likely feels bad (code facts only)

**A. No group coordination: every enemy attacks whenever its own timer allows.**
- An enemy attacks when `StateTimer <= 0 && AttackCooldown <= 0 && Dist <= MaxAttackRangeCm` (`AshenAIController.cpp:603-606`). Nothing checks how many allies are already attacking. There is no token, slot or director.
- The cooldowns are very short. Hound: 0.24–0.50 s (`AshenEnemyCharacter.cpp:942-943`). Wave 3: 0.25–0.50 s (`AshenDuelWaveDataAsset.cpp:123-124`). The circle time between attacks is only `CooldownMin*0.45 .. CooldownMax*0.65` (`AshenAIController.cpp:689`). So any pack attacks in near-continuous overlapping waves. This is the "two enemies are far harder than one" failure that the battle-circle literature describes.
- "Flanking" is a repulsion vector from every other enemy within 240 cm (`:143-172`). It spreads enemies apart but never assigns positions around the player. Enemies can still stack in front of the player or all sit behind them.

**B. Telegraphs are short, scaled down twice, and not tied to the animation.**
- Base windups are 0.58 s for slashes, 0.52 s for thrusts and 0.72 s for overheads (`AshenEnemyCharacter.cpp:182-209`).
- They are then divided by `AttackSpeedScale` (`:865-869`) and divided again by the Dexterity multiplier (`AshenCombatComponent.cpp:722`, `AshenAttributeSet.cpp:120-125`).
  - Hound: Dex 15 and scale 1.08 give a slash windup of about 0.48 s. The comment at `AshenEnemyCharacter.cpp:934` says "Readable lunge windup hold", but a scale above 1 *shortens* the windup.
  - Rival Knight: Dex 13 gives about 0.54 s.
  - Wave 3 Champion: Dex 13 and scale 1.12 give about 0.48 s.
- The parry glint fires at 56% of the windup (`AshenEnemyCharacter.cpp:1151-1158`). That leaves only about 0.21–0.24 s from glint to Active frames. Ubisoft treats roughly 233 ms of available reaction time as "difficult to react to at a high level" (https://www.ubisoft.com/en-us/game/for-honor/news-updates/9OPowoU28h2YRO8zSvw5z/testing-grounds-how-attacks-are-changing).
- The attack clip's play rate is fitted to the *total* windup+active+recovery time and clamped to 0.55–1.45 (`AshenEnemyCharacter.cpp:1340-1345`). The clip's real contact frame therefore does not line up with the code's `Active` phase. When the clamp kicks in, the clip does not even fit the timer. The player reads one timing from the animation while the damage arrives on another. This is probably the single biggest "feels bad" cause in a 1v1.

**C. The hit volume is aimed at the player, so lateral dodges don't work.**
- During `Active`, the AI deliberately stops turning the body "so Dodge-Steps work" (`AshenAIController.cpp:392-396`).
- But `PerformActiveBladeSweep` re-aims the sweep at `CombatTargetActor` on *every* Active tick (`AshenCombatComponent.cpp:1314-1321`). The AI writes that target every frame (`AshenAIController.cpp:362`).
- During windup the body turns at `RInterpTo` speed 14 (`:260`), which is near-instant. On top of that come a forward walk input during windup (`:620-628`), a `LaunchCharacter` lunge of 140–210 on Active (`AshenCombatComponent.cpp:1180-1200`), and a manual root-motion offset (`AshenEnemyCharacter.cpp:1183-1194`).
- In practice, sidestepping and backstepping both fail. Only a parry, block, or full range escape works.

**D. Reactions that no human could make, enshrined in a test.**
- The reactive block is rolled on the *same frame* the AI sees the player enter `Windup` (`AshenAIController.cpp:398-421`). There is no reaction delay and no perception check. Line 400 only checks distance, not facing or LOS.
- The test asserts this. It expects a block within one 0.02 s tick of the player's windup (`AshenCombatTests.cpp:589-597`).
- The "punish" logic jumps an attack in on the first frame the player enters `Recovery` (`AshenAIController.cpp:583-588`).
- These are the "input reading" patterns players resent in Souls games. Even FromSoftware's version reacts to the *animation* start, not the button (https://www.pcgamer.com/elden-ring-dataminer-explains-why-enemies-smack-you-when-you-reach-for-a-potion; https://gamesradar.com/heres-why-elden-ring-enemies-stab-you-every-time-you-try-to-heal).

**E. Movement and locomotion fight each other.**
- There are two writers of `MaxWalkSpeed`:
  - The controller sets `ApproachSpeed`/`CircleSpeed` (`AshenAIController.cpp:516, 590, 625`).
  - The pawn's `Tick` interpolates it back toward `BaseMoveSpeed` every frame (`AshenEnemyCharacter.cpp:1176-1180`).
  - The speed you actually get depends on tick order **[needs runtime verification]**.
- `CloseBias` is re-rolled with `FMath::FRand()` *every tick* (`AshenAIController.cpp:595`). The target spacing therefore jitters between -22 and -8 cm each frame.
- Circling aims at a point 115 cm off to the side that is recomputed every frame (`:596-601`). The result is a constant orbit with no pauses, stops or step-ins.
- `StrafeSign` only flips on state changes.
- Locomotion is one forward walk clip blended by speed (`AshenEnemyCharacter.cpp:1196-1206`). There is no strafe or backpedal blendspace, so circling and the windup step-in will foot-slide.
- `MoveNorm` is forced to 0 whenever the combat phase isn't `Idle`. An enemy moving during windup therefore glides in its idle/attack pose.
- Hand-rolled whisker traces (`:98-131`) and a dual low-obstacle trace (`:67-96`) run every tick. `MoveToActor` is only used when the AI decides it should be (`:519-539`). Steering otherwise goes through raw `AddMovementInput`, with no crowd avoidance (no RVO, no Detour).

**F. Hit reactions don't change what the AI decides.**
- A stagger simply freezes the brain (`AshenAIController.cpp:364-372`). Afterwards the AI resumes its old state and timer. There is no "back off after being hit", no "retreat when hurt", and no change of intent.
- `RetreatRecover` exists in the enum, but nothing ever enters it. Only its exit is coded (`:715-720`).
- `bHasSwingPoise` gives every enemy, including fodder, poise from 50% of windup onward (`AshenCombatComponent.cpp:1146-1156`). Fodder should be the most interruptible thing in a horde game.

**G. Perception and targeting.**
- Targeting is `GetPlayerPawn(World, 0)` every tick, falling back to the first `AAshenCharacter` (`AshenAIController.cpp:265-279`). It is single-player only.
- There is no `UAIPerceptionComponent`. Sight is one line trace, and only in `Idle` (`:471-500`).
- Aggro is a 1450 cm radius. Once aggroed, the AI never loses interest and never investigates.
- Ally alert uses a `TActorIterator` within 680 cm (`:211-238`).

**H. Structure and maintenance.**
- All behaviour lives in one switch inside `Tick`, controlled by booleans: `bFeintPlannedThisSwing`, `bFeintedLastSwing`, `PendingFeintFollowupTimer`, `bPendingBlockCounter`, `bEvaluatedPlayerWindup`, `bBossEnragedPhase`, and others.
- Attack choice is a fixed rotating pattern per role (`:281-338`). It ignores distance, the player's state, and which attacks are still in range.
- There are many magic numbers: 115 cm strafe, 240 cm separation, 680 cm alert, 0.14 s feint follow-up, 2.8/2.4 s attack timeouts, 260 cm, 280–840 cm cast band.
- Performance: each enemy runs an O(N) actor iteration (`:153`) and 1–5 line traces per tick. At 40 goblins that is O(N²) work plus 40–200 traces per frame. It is fine at 3 enemies and wasteful at 40.
- Animation loading is a chain of three silent fallbacks: John, then Manny, then Enemy_Swordsman (`AshenEnemyCharacter.cpp:423-470`). `SafeLoadAnim` returns `nullptr` without logging an error, which violates the "Fail Loudly" rule in `AGENTS.md`.

**I. Multiplayer readiness: none.**
- The source has no `bReplicates`, `DOREPLIFETIME` or `HasAuthority` (checked with grep).
- `UAshenCombatComponent` phase state, the parry glint and hit reactions are all local.
- Root motion is applied with `AddActorWorldOffset` outside `CharacterMovementComponent` (`AshenEnemyCharacter.cpp:1189-1193`). That will not replicate or correct properly.

### 1.3 What is worth keeping

- **The combat phase model** (`Windup/Active/Recovery/Blocking/Staggered`) and the outcome resolution (parry/clash/block/guard-break/riposte) in `UAshenCombatComponent`. It is shared by player and enemy, and those rules are sound.
- **The swept blade trace with wall occlusion** (`AshenCombatComponent.cpp:1353-1400`), once the aim is decoupled from the target (see 1.2 C).
- **Posture break and knockdown thresholds per role**, as data.
- **`FAshenDuelWaveConfig` as a starting point for tuning fields**. The fields should move into a dedicated archetype DataAsset (Part 3).

---

## Part 2: Research findings

### 2.1 Horde melee (Left 4 Dead, Vermintide 2, Darktide, Doom)

- **The AI Director (Left 4 Dead).** Valve's director tracks each survivor's "intensity" and cycles *Build Up → Sustain Peak → Peak Fade → Relax*. It spawns mobs and specials out of the players' sight, and it adapts: more pressure when players are doing well, less when they struggle. Primary slides: Booth, "The AI Systems of Left 4 Dead" (https://cdn.fastly.steamstatic.com/apps/valve/2009/ai_systems_of_l4d_mike_booth.pdf **[UNVERIFIED: could not fetch; summarised from search results]**). Valve's own director-script knobs, such as `SustainPeakMinTime` and `RelaxMinInterval`, are listed at https://developer.valvesoftware.com/wiki/Left_4_Dead_2/Scripting/Director_Scripts. Lesson: pacing (*when* pressure arrives) matters as much as individual behaviour.
- **The slot system (Vermintide / Darktide).** Fatshark says most enemies use a "Slot System". It moves enemies into slots around each player, spaces them out, simulates collision, helps performance, and stops everyone rushing at once and one-shotting the player. Darktide adds "combat vectors" so that ranged enemies stay in front of the player and melee enemies form a wall in front of them. Sources: Darktide 101 dev blog (https://forums.fatsharkgames.com/t/darktide-101-enemy-design-and-prototyping-dev-blog/98452 **[UNVERIFIED: summary only]**), fan study of the same post (https://workmcaleny.blogspot.com/2024/09/design-study-darktide-101-enemy-design.html), Martin Wahlund on Vermintide 1's slot system (https://80.lv/articles/warhammer-vermintide-stingray-interview/). Fatshark says it was directly influenced by the L4D director (https://www.pcgamesn.com/warhammer-vermintide-2/vermintide-2-horde-games).
- **Attack tokens (Doom 2016).** There is a shared pool of attack tokens, and an enemy must hold one to attack. Each attack type has a limited count. Higher difficulty means more tokens. An enemy can steal a token, which cancels the victim's attack, usually from an off-screen enemy so the player doesn't notice. Sources: https://www.gamedeveloper.com/design/cyber-demons-the-ai-of-doom-2016- (AI and Games, **[UNVERIFIED: summary only]**); Jake Campbell, "Bringing Hell to Life: AI and Full Body Animation in DOOM", GDC 2017 (https://gdcvault.com/play/1024186/Bringing-Hell-to-Life-AI). That talk's key point is that combat AI is built on flexible full-body animation, not on a separate brain that drives animation as an afterthought.
- **The battle circle.** It caps simultaneous attackers and only lets enemies strike when the player can respond. Its key tuning lever is the attacker cap (https://code.tutsplus.com/battle-circle-ai-let-your-player-feel-like-theyre-fighting-lots-of-enemies--gamedev-13535t). Arkham crowds of 10+ rarely attack at the same moment (https://gamedesignskills.com/game-design/batman-arkham-combat/).
- **Staggers in Darktide** are threshold-based (health, "hit mass", stagger thresholds per breed), and Fatshark tunes "stagger override directions" for predictability (Darktide patch notes via https://darktide.gameslantern.com/news/nightmares-visions-early-balance-look-dev-blog-pt-2 **[UNVERIFIED detail]**). In Vermintide-style games, fodder is staggered by almost anything and elites need heavier hits. That is why cleave and push feel powerful **[UNVERIFIED: common-knowledge design pattern, no primary source fetched]**.
- **Specials vs fodder.** In both L4D and Vermintide, the director spawns *specials* separately from the horde. Specials are disablers and disruptors with distinct audio cues, and they break up a group's formation (https://www.pcgamer.com/with-new-enemies-new-loot-and-mod-support-warhammer-vermintide-2-is-your-next-big-co-op-game). Audio telegraphs carry much of the readability.

### 2.2 1v1 melee that feels good

- **Telegraph anatomy.** Enemy attacks are authored as anticipation → strike → recovery. Fairness comes from the anticipation being *visually distinct and consistent per move*, and from the recovery being a real punish window. See "Anatomy of an Enemy Attack in Dark Souls 3" (https://www.gamedeveloper.com/game-platforms/anatomy-of-an-enemy-attack-in-dark-souls-3 **[UNVERIFIED: title confirmed, not read]**) and Vossen, "Enemy Design and Enemy AI for Melee Combat Systems" (https://gamedeveloper.com/design/enemy-design-and-enemy-ai-for-melee-combat-systems). Vossen's industry interviews found enemies rated as *more* important to good melee than level design.
- **Reaction budgets.** For Honor: a 400 ms attack is visible for about 333 ms after a 33 ms input delay, which leaves about 233 ms to react. Ubisoft calls this hard at a high level (https://www.ubisoft.com/en-us/game/for-honor/news-updates/9OPowoU28h2YRO8zSvw5z/testing-grounds-how-attacks-are-changing; https://www.ubisoft.com/en-us/game/for-honor/news-updates/4qgcoZf3m61lpWD8GlN4JO/input-delay-in-for-honor). Our enemies' glint-to-hit time (about 210–240 ms) sits exactly at that "hard" edge, while being presented as the *easy* readable tell.
- **Reading the player.** FromSoftware AI reacts to the player's *animation* start (heal, dodge), not the raw input. It is still perceived as cheating when it is instant and certain (PC Gamer and GamesRadar links in 1.2 D). Better practice: give the AI a reaction delay drawn from a human-like distribution (for example 180–350 ms), an awareness gate (it must be facing the player and have line of sight), and a probability per archetype. Make the behaviour *learnable* rather than random.
- **Feints and mixups** are only fair if the feint is readable as a feint at least sometimes, and if mixups come from a *small* set of options with distinct tells. For Honor's bot work (Ubisoft La Forge RL bots, https://www.ubisoft.com/en-us/studio/laforge/news/6cY2C5m3H5RkFAAsiPYpRh/talk-at-cedec-joshua-romoff-talks-about-how-we-can-build-efficient-player-bots-using-deep-reinforcement-learning) shows that strong bots must be *constrained* to be fun. Not relevant for implementation here, but it supports the point that difficulty should come from rules, not superhuman perception.
- **Kingdom Come / Mordhau bots.** No primary technical sources were found in this pass **[UNVERIFIED / not researched further]**. Don't base design decisions on them.

### 2.3 UE5 architecture options

| Option | Fit for this project | Notes |
|---|---|---|
| **StateTree** (`UStateTreeAIComponent`) | **Recommended** for per-agent behaviour | It is a hierarchical state machine with selectors, enter conditions, and transitions on task completion or events (https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-state-tree-in-unreal-engine). It works well with C++ tasks and evaluators, it is already in `Build.cs`, and it is also Mass's behaviour layer. Community benchmarks of BT vs ST performance conflict (https://forums.unrealengine.com/t/statetree-performance-vs-behaviortree/2705328) **[UNVERIFIED]**. Measure at 60 agents in this project. |
| Behavior Tree + Blackboard | Viable, mature | Event-driven (https://dev.epicgames.com/documentation/en-us/unreal-engine/behavior-tree-in-unreal-engine---overview). It would be a second system next to the StateTree that is already linked. No strong reason to pick it over StateTree here. |
| Utility scoring | **Use inside** StateTree for attack/move *selection* | Score candidate attacks by range, player state, ally slots and cooldowns. This replaces the fixed rotating patterns. |
| GOAP | Not recommended | Planning gains little for melee where most actions are reactive. It adds cost and debugging pain. |
| EQS | Use sparingly | It is good for choosing a flank or wait slot around the player, or a retreat point. Run it on events, not per tick. |
| Smart Objects | Later | For camp, idle and ambient goblin behaviour, not combat. |
| **Mass AI** | **Not for the 20–60 melee goblins** | Mass is a data-oriented ECS for crowds. Its strengths are representation LOD, ZoneGraph navigation and force avoidance (https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-mass-gameplay-in-unreal-engine). Melee goblins need per-agent montages, hit traces, GAS, ragdoll and dismemberment, which all need full Actors. Community reports say Mass leans toward path- and ZoneGraph-driven crowds (https://forums.unrealengine.com/t/mass-ai-entity/2164117). Revisit only for distant ambient hordes (100+) that turn into Actors when close. |
| Avoidance | **Detour Crowd** (`UCrowdFollowingComponent`) | Detour respects the navmesh. RVO doesn't, and the two shouldn't be mixed (https://dev.epicgames.com/documentation/unreal-engine/using-avoidance-with-the-navigation-system-in-unreal-engine). Forum reports say Detour struggles at hundreds of agents (https://forums.unrealengine.com/t/detour-crowds-vs-rvo-avoidance/313908/2), which is fine at 20–60. Slot targets keep most goblins out of each other's way anyway. |
| Attacks | **Root-motion montages + Motion Warping** | Warp the lunge toward a warp target with a *capped* distance and rotation, then stop warping at the start of Active (https://dev.epicgames.com/documentation/en-us/unreal-engine/motion-warping-in-unreal-engine). This gives an honest commitment point: the enemy tracks during anticipation and is locked during the strike. Root motion through CMC also replicates, unlike `AddActorWorldOffset`. |
| Telegraph timing | **Anim notify states** in the montage (`Windup`, `ParryTell`, `Active`, `Recovery`, `CancelWindow`) | The animation becomes the single source of truth for timing and replaces code timers plus play-rate fitting (1.2 B). |

### 2.4 Co-op replication implications

- AI controllers exist only on the server. Clients see enemies as simulated proxies through `CharacterMovementComponent` (https://forums.unrealengine.com/t/replicating-aicontroller/323196; https://dev.epicgames.com/documentation/en-us/unreal-engine/understanding-networked-movement-in-the-character-movement-component-for-unreal-engine). StateTree, the slot manager, the director and token arbitration should therefore be server-only subsystems from day one.
- Enemy combat phase and current attack ID must replicate, so clients play the same montage. Use replicated montage or GAS ability state, or a small replicated struct. Hit resolution should be server-authoritative for enemy-to-player hits. For player-to-enemy hits, a common choice is client-predicted with server validation **[design choice, not sourced]**.
- Use montage root motion and Motion Warping through CMC. Remove `AddActorWorldOffset` root motion and `LaunchCharacter` lunges.
- Attack slots and tokens must be **per player**. Each player gets their own slot ring and token pool, and the director weighs pressure per player, as Vermintide does for co-op.
- For Honor's GDC 2017 talk "Deterministic vs. Replicated AI" (https://gdcvault.com/play/1024035) is the reference for the alternative lockstep approach. Not recommended for a hobby co-op project.

---

## Part 3: Recommended architecture and phased plan

### 3.1 Target architecture

```
UAshenCombatDirectorSubsystem (UWorldSubsystem, server-only)
  ├─ per-player FAshenAttackerRing: N melee slots (inner, attacking) + M wait slots (outer ring)
  ├─ per-player token pools by attack weight (Light=1, Heavy=2, Special=3), budget from difficulty
  ├─ pacing: per-player intensity (damage taken, enemies in ring) → BuildUp/Peak/Relax (later phase)
  └─ debug draw + telemetry export (JSON)

AAshenAIController (thin) → UStateTreeAIComponent running ST_Goblin / ST_Rival assets
  StateTree C++ tasks: AcquireTarget, MoveToSlot, HoldWaitSlot, RequestToken, ExecuteAttack(montage),
                       ReactToHit, Retreat, Block(with reaction delay), Feint
  Evaluators: TargetInfo (dist, facing, player phase via perception w/ delay), SlotAssignment
  Utility scorer: picks attack from UAshenEnemyArchetype->Attacks by range/angle/player state

UAshenEnemyArchetype (UPrimaryDataAsset)  ← replaces the role switch + FAshenDuelWaveConfig AI fields
  Attacks[]: montage, token cost, min/max range, angle, cooldown, can-chain-into, interruptible-by
  Stagger thresholds (light/heavy/push), poise policy, reaction-delay distribution, aggression, spacing

Attacks as montages with notify states: Windup / ParryTell / Active / Recovery / CancelWindow / WarpWindow
```

**Rival climbers (later)** use the same StateTree tasks with a `bUsesDirectorTokens = false` archetype flag. They don't queue politely. They take slots in the ring, but every rival in range may attack. The "fairness" then comes from readable telegraphs, human-like reaction delays and readable feints, not from a cap on attackers. That meets the owner's requirement that several climbers need allies or overwhelming strength.

### 3.2 Keep / rewrite / delete

- **Keep:** `UAshenCombatComponent` outcome rules (parry/clash/block/riposte/posture), the swept trace with wall occlusion, and the knockdown and ragdoll systems.
- **Change in `UAshenCombatComponent`:** drive phase timing from montage notifies, not code timers. Stop re-aiming the enemy sweep at `CombatTargetActor` during Active (`AshenCombatComponent.cpp:1314-1321`). Remove `LaunchCharacter` lunges in favour of root motion.
- **Rewrite:** `AAshenAIController::Tick` state machine → StateTree plus C++ tasks. Attack patterns → utility selection from archetype data. Reactive block → perception-delayed decision.
- **Delete** (once replaced, per the `AGENTS.md` dead-code rule):
  - the `EAshenDuelAIState` switch;
  - `ComputeAllyFlankSeparation` (replaced by slots plus Detour);
  - `ApplyObstacleAvoidance` and `HasLowObstacleBetween` whisker traces (replaced by navmesh plus Detour);
  - the unused `RetreatRecover` state;
  - the 3-way silent anim fallback chain, which should become a hard `Error`;
  - the second `MaxWalkSpeed` writer;
  - the duel-wave AI fields once the gauntlet uses archetypes;
  - the `CombosFeintsAndReactiveBlock` test assertion of a 1-tick reaction.

### 3.3 Phases (small, bisectable commits)

| Phase | Goal | Done when (headless) | Owner judges in PIE |
|---|---|---|---|
| **0. Instrument** | Add AI telemetry before changing anything: per-attack windup start, ParryTell time, Active start, attacker id, concurrent attackers, distance to target, and the agent's move target. Export JSON from a headless soak. | A baseline report exists for the current Hound pack of 5 vs a dummy player. | — |
| **1. Honest attack timing** | Montage notifies define the phases. Remove the double speed scaling. Stop re-aiming the sweep. Add a Motion Warping window that ends at Active start. | Telegraph lead time (ParryTell→Active) matches the authored value ±1 frame on every attack. The Active hit volume does not hit a dummy that moved ≥ X cm laterally before Active. | Do swings *look* like where they hit? Can sidestepping be learned? |
| **2. Director + slots + tokens** | `UAshenCombatDirectorSubsystem` with a per-player ring and token pool. Goblin StateTree: approach → wait slot → request token → attack slot → attack → release → back off. Detour crowd. | At most K concurrent token holders at all times (K from data). There is a minimum gap between attack *starts* from different goblins. No two goblins share a slot. Stuck rate is 0 over a 5-minute soak. | Does a pack of 8 feel like pressure without unfair pile-ons? |
| **3. Goblin archetype vertical slice** | One goblin model with 3–4 attacks: a quick stab, a 2-hit flurry, a leaping overhead special (heavy token), and a shove. Stagger on almost any hit. Fodder has no poise. Reaction delay for dodging is about 250–400 ms with low probability. | Spacing histogram: the inner ring sits at the target radius ± tolerance. Stagger interrupt rate on fodder is ≥ 95% for light hits. | **First vertical goal:** a goblin pack of 8, plus 2 specials later, against a 1h sword + 2 spells (fireball, chill). The fight must feel good in L_DungeonGym. |
| **4. Pacing director** | Intensity tracking per player. Wave and trickle spawns out of sight. A relax window after a peak. | Intensity trace shows peak/relax cycles. No spawns within the player's view frustum. | Does a 10-minute run have rhythm? |
| **5. Rival climber 1v1** | The same tasks without the token cap. Perception-delayed reads, readable feints, a punish only during real player recovery. Memory of the player's favourite opener (see `docs/GAME_SYSTEMS_DESIGN.md:538`). | Reaction delay distribution matches the configured percentiles. Feint rate ≤ configured. 2–3 rivals attack concurrently with no cap. | Do duels feel tense and fair? Do 3 rivals feel deadly-but-earned? |
| **6. Replication pass** | Server-only director and AI. Replicated enemy combat phase and montage. CMC root motion. | Listen-server plus one client headless test: client-observed attack montage start is within one net update of the server. Token invariant holds per player. | Co-op playtest with a friend. |

### 3.4 Headless checks agents can run (`-NullRHI` automation)

These checks prove logic and timing only, not feel.

1. **Token concurrency.** Spawn 12 goblins around a dummy player and simulate 120 s. Assert that `max(concurrent token holders) ≤ K` and `max(heavy tokens) ≤ H` per player.
2. **Telegraph lead consistency.** For every attack event, `ActiveStart − ParryTellStart` equals the archetype's authored value ±16 ms. The tell must come from a montage notify, not a code fraction.
3. **Attack-start spacing.** The minimum time between attack starts by different agents on the same player is ≥ the configured gap (for example 0.35 s).
4. **Commitment honesty.** The dummy strafes 150 cm in 0.2 s right before Active. Assert that a lateral-arc attack misses and a wide sweep still hits (authored per attack).
5. **Spacing distribution.** Sample agent–player distances. The inner ring mean is within ±15 cm of target and the outer ring sits beyond the attack range. Zero overlaps under capsule radius × 2.
6. **Stuck / idle rate.** Agents with no progress toward their slot for more than 3 s make up 0% of the soak.
7. **Reaction delay.** Rival block and dodge decisions after player windup start follow the configured distribution (p10/p50/p90). None are under 150 ms.
8. **Interrupt rules.** A light hit on goblin windup interrupts; a light hit on a brute's heavy windup does not.
9. **Fail loudly.** A missing montage, notify or archetype logs `Error` and fails the test, with no fallback chain.
10. **Perf budget** (rendered, not NullRHI): 40 goblins in L_DungeonGym, with an AI tick + nav + traces budget of ≤ 1.5 ms on the i9-13900K **[target to be confirmed by owner]**.

**Only the owner can judge:**
- whether telegraphs *read* in first person;
- whether pressure feels fair;
- whether goblins feel like goblins (skittish and cowardly when alone, bold in numbers);
- hit-reaction weight;
- whether rivals feel smart without feeling psychic;
- whether pacing has rhythm.

---

## Sources (consolidated)

- Valve, Booth, *The AI Systems of Left 4 Dead* (2009): https://cdn.fastly.steamstatic.com/apps/valve/2009/ai_systems_of_l4d_mike_booth.pdf **[UNVERIFIED: not fetched]**
- Valve Developer Wiki, L4D2 Director Scripts: https://developer.valvesoftware.com/wiki/Left_4_Dead_2/Scripting/Director_Scripts
- Fatshark, *Darktide 101: Enemy Design and Prototyping*: https://forums.fatsharkgames.com/t/darktide-101-enemy-design-and-prototyping-dev-blog/98452 **[UNVERIFIED: not fetched]**
- Fatshark, *Dev Blog: Hybrid Combat*: https://forums.fatsharkgames.com/t/dev-blog-hybrid-combat/49023 **[UNVERIFIED: not fetched]**
- 80.lv, Vermintide Stingray interview: https://80.lv/articles/warhammer-vermintide-stingray-interview/
- AI and Games, *Cyber Demons: The AI of DOOM (2016)*: https://www.gamedeveloper.com/design/cyber-demons-the-ai-of-doom-2016- **[UNVERIFIED: not fetched]**
- GDC Vault, Campbell, *Bringing Hell to Life* (2017): https://gdcvault.com/play/1024186/Bringing-Hell-to-Life-AI
- Tuts+, *Battle Circle AI*: https://code.tutsplus.com/battle-circle-ai-let-your-player-feel-like-theyre-fighting-lots-of-enemies--gamedev-13535t
- Vossen, *Enemy Design and Enemy AI for Melee Combat Systems*: https://gamedeveloper.com/design/enemy-design-and-enemy-ai-for-melee-combat-systems
- Ubisoft, For Honor attack timing and input delay: links in 2.2
- GDC Vault, *Deterministic vs. Replicated AI: For Honor*: https://gdcvault.com/play/1024035
- GDC Vault, *Squad Coordination in Days Gone*: https://gdcvault.com/play/1027237/AI-Summit-Squad-Coordination-in
- Epic docs: StateTree, Behavior Tree, Avoidance, Motion Warping, Mass Gameplay, CMC networking (links inline in 2.3 and 2.4)

---

## Addendum (2026-12-06) — Hayden playtest note: knight duels were *too easy* ("just hammering NPCs until they died")

This contradicts the "too-fast telegraphs" reading above only on the surface: individual enemy swings are short, but
the player rarely lets them happen. Likely causes in code (read, not yet measured in PIE):
- **Flinch-lock.** Every clean non-heavy hit on an enemy that is idle, moving, or <50% into its windup triggers a
  0.34 s flinch (`AshenCombatComponent.cpp:1146-1154`); heavies and overheads always interrupt. Player light attacks
  are 0.20–0.23 s windup + 0.16 s active (`WeaponDataAsset.cpp:69-125`), so a chained light combo can re-flinch the
  enemy before it ever reaches swing poise.
- **No defensive answer while being hit.** The AI skips its logic while staggered (`AshenAIController.cpp:365`); the
  reactive block is a single 42% roll per player windup, only from Idle in Approach/Circle (`:398-421`). Nothing
  makes an enemy block a combo it is already eating, back off, dodge, or shove the player away.
- **No hit-reaction budget / hyper-armour** for elites or rivals, and no AI awareness of player stamina or spam.

Implications for the rebuild (A1–A2):
- Per-enemy **poise/hit-reaction budget**: fodder flinches, elites and rivals flinch only on heavies/posture events;
  after N flinches in a window, gain brief hyper-armour or a combo-breaker (shove, backstep, dodge).
- **Defence that adapts to the player:** rivals block-chain repeated lights, parry predictable patterns, punish whiffs
  and recovery; read stamina.
- Headless checks to add: "max consecutive flinches before enemy acts" and "time-to-kill vs. light-spam bot" per enemy
  type — a light-spam bot should *lose* to a rival.
