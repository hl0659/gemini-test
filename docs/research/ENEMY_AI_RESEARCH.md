# Enemy AI Research and Overhaul Plan (Goblin Packs, then Rival Climbers)

> Research and audit only; no code changed. 2026-12-06. Scope: `Source/AshenCombat` AI (see `docs/ROADMAP.md`). Line refs re-checked 2026-12-06.
> Logic tests prove logic only; the owner judges feel in live PIE (`AGENTS.md`). **[UNVERIFIED]** = primary source not fetched (Fatshark, Steam CDN, gamedeveloper.com blocked); claim taken from search summaries.
> Peer review folded in: Gemini's Session 33 review, in git history (A1 anim blocker, flinch-lock math, co-op decision).

## 1. Why the current AI feels bad (code audit)

**What exists:** 7-state hand-written FSM in `AshenAIController.cpp` `Tick()` (`:340-722`, enum `AshenAIController.h:16-26`); `UStateTreeAIComponent` created but never started (`AshenAIController.cpp:19-23`); tuning in `FAshenDuelWaveConfig` reused for every role (`AshenEnemyCharacter.cpp:911-1127`); 1973-line `AshenEnemyCharacter.cpp` does roles, anims, root motion, ragdoll, dismemberment, cast, glint. Tests (`AshenCombatTests.cpp:536-700`, `:1213`) check events happen, not timing or fairness. No goblins; closest is `PackSwarmer` hound using humanoid attack vectors (`AshenAIController.cpp:297-307`).

| # | Problem | Evidence |
|---|---|---|
| **A1 blocker** | Anim system cannot do montages/notifies/CMC root motion. `FAshenAnimInstanceProxy::Evaluate` samples raw `UAnimSequence` — no AnimGraph, slot, `UAnimNotifyState`; hence manual `AddActorWorldOffset`. MotionWarping not enabled in `.uproject`/`Build.cs`. | `AshenAnimInstance.h:102-131`; `AshenEnemyCharacter.cpp:1183-1194` |
| A | No group coordination: attack when own timer allows; no token/slot/director. | `AshenAIController.cpp:604-606` |
| A | Cooldowns tiny → overlapping waves. Hound 0.24–0.50 s; Wave3 0.25–0.50 s; circle time `CooldownMin*0.45..Max*0.65`. | `AshenEnemyCharacter.cpp:942-943`; `AshenDuelWaveDataAsset.cpp:123-124`; `AshenAIController.cpp:689` |
| A | "Flanking" = repulsion from allies in 240 cm; no assigned positions. | `AshenAIController.cpp:143-172` |
| B | Windups 0.58/0.52/0.72 s, divided by `AttackSpeedScale` **and** Dex multiplier (double scaling) → ~0.48–0.54 s. Hound comment "Readable lunge windup hold" on scale 1.08 actually shortens it. | `AshenEnemyCharacter.cpp:182-209, 865-869, 934`; `AshenCombatComponent.cpp:722`; `AshenAttributeSet.cpp:120-125` |
| B | Parry glint at 56% windup → ~0.21–0.24 s glint-to-Active, at For Honor's "hard at high level" ~233 ms. | `AshenEnemyCharacter.cpp:1159`; [Ubisoft](https://www.ubisoft.com/en-us/game/for-honor/news-updates/9OPowoU28h2YRO8zSvw5z/testing-grounds-how-attacks-are-changing) |
| B | Clip PlayRate fitted to total W+A+R, clamped 0.55–1.45 → contact frame ≠ code `Active`. Likely biggest 1v1 "feels bad". | `AshenEnemyCharacter.cpp:1340-1345` |
| C | Body stops turning in Active, but sweep re-aims at `CombatTargetActor` every Active tick (target set every frame) → sidesteps fail. | `AshenAIController.cpp:362, 392-396`; `AshenCombatComponent.cpp:1314-1321` |
| C | Plus RInterp speed 14 in windup, forward walk in windup, `LaunchCharacter` lunge on Active, manual root-motion offset. | `AshenAIController.cpp:260, 620-628`; `AshenCombatComponent.cpp:1199`; `AshenEnemyCharacter.cpp:1183-1194` |
| D | Reactive block rolled the same frame player enters Windup; distance check only, no facing/LOS/delay. Test asserts 1-tick (0.02 s) reaction. | `AshenAIController.cpp:398-421`; `AshenCombatTests.cpp:589-597` |
| D | Punish jumps in on first frame of player Recovery. | `AshenAIController.cpp:583-588` |
| E | Two `MaxWalkSpeed` writers (controller vs pawn FInterp) — result tick-order dependent **[needs runtime verification]**. | `AshenAIController.cpp:516, 590, 626`; `AshenEnemyCharacter.cpp:1176-1180` |
| E | `CloseBias` re-rolled every tick; 115 cm orbit point recomputed per frame; one forward walk clip (foot-slide), `MoveNorm=0` outside Idle; whisker traces every tick, no crowd avoidance. | `AshenAIController.cpp:595-601, 67-131, 519-539`; `AshenEnemyCharacter.cpp:1195-1205` |
| F | Stagger freezes brain, resumes old state; `RetreatRecover` never entered; every enemy incl. fodder gets swing poise from 50% windup. | `AshenAIController.cpp:364-372, 715-720`; `AshenCombatComponent.cpp:1148-1156` |
| G | Target = player pawn 0; no `UAIPerceptionComponent`; one LOS trace in Idle; 1450 cm aggro, never de-aggro; ally alert via `TActorIterator`. | `AshenAIController.cpp:265-279, 471-500, 211-238` |
| H | Bool-flag soup in one switch; fixed rotating attack patterns; magic numbers; O(N²) actor iteration + 1–5 traces/agent/tick. | `AshenAIController.cpp:281-338, 153` |
| H | Silent 3-way anim fallback John → Manny → Enemy_Swordsman; `SafeLoadAnim` returns `nullptr` without Error (violates Fail Loudly). | `AshenEnemyCharacter.cpp:423-470` |
| I | Zero replication (`bReplicates`/`DOREPLIFETIME`/`HasAuthority` grep = 0); root motion outside CMC won't replicate. | `AshenEnemyCharacter.cpp:1192` |

**Addendum — owner playtest: knight duels too easy ("hammering NPCs until they died").** Swings are short but rarely happen:
- **Flinch-lock is guaranteed, not likely.** Player light combo: windup 0.20–0.23 + active 0.16 + cancel at 40% of recovery → ~0.46 s hit-to-hit (`WeaponDataAsset.cpp:69-135`, `AshenCombatComponent.cpp:314-320`). Enemy: 0.34 s flinch + ~0.25 s to reach 50%-windup poise (`AshenCombatComponent.cpp:1148-1156`) = ~0.59 s > 0.46 s → light-spam stunlock unless the frame-1 block roll fires.
- No defence while being hit: brain skips while staggered (`AshenAIController.cpp:365`); block is one 42% roll per player windup, only from Idle in Approach/Circle (`:398-421`). No block-chain, backstep, shove, hyper-armour, or stamina/spam awareness.

**Keep:** phase model + outcome rules (parry/clash/block/guard-break/riposte/posture) in `UAshenCombatComponent`; swept blade trace with wall occlusion (`AshenCombatComponent.cpp:1353-1400`) once aim is decoupled; per-role posture/knockdown thresholds; `FAshenDuelWaveConfig` fields as seed for an archetype asset.

## 2. Key research takeaways

- **Pacing director (L4D):** per-survivor intensity, Build Up → Peak → Fade → Relax; spawns out of sight. [Booth slides](https://cdn.fastly.steamstatic.com/apps/valve/2009/ai_systems_of_l4d_mike_booth.pdf) **[UNVERIFIED]**; [L4D2 director scripts](https://developer.valvesoftware.com/wiki/Left_4_Dead_2/Scripting/Director_Scripts).
- **Slot system (Vermintide/Darktide):** enemies take slots around each player, spaced, no all-rush; Darktide "combat vectors" keep melee as a wall in front. [Darktide 101](https://forums.fatsharkgames.com/t/darktide-101-enemy-design-and-prototyping-dev-blog/98452) **[UNVERIFIED]**; [fan study](https://workmcaleny.blogspot.com/2024/09/design-study-darktide-101-enemy-design.html); [80.lv Vermintide](https://80.lv/articles/warhammer-vermintide-stingray-interview/); [Hybrid Combat](https://forums.fatsharkgames.com/t/dev-blog-hybrid-combat/49023) **[UNVERIFIED]**; L4D influence ([PCGamesN](https://www.pcgamesn.com/warhammer-vermintide-2/vermintide-2-horde-games)).
- **Attack tokens (Doom 2016):** shared pool per attack type, scales with difficulty, off-screen token steal. [AI and Games](https://www.gamedeveloper.com/design/cyber-demons-the-ai-of-doom-2016-) **[UNVERIFIED]**; [Campbell GDC 2017](https://gdcvault.com/play/1024186/Bringing-Hell-to-Life-AI): AI built on full-body animation, not bolted on.
- **Battle circle:** cap simultaneous attackers ([Tuts+](https://code.tutsplus.com/battle-circle-ai-let-your-player-feel-like-theyre-fighting-lots-of-enemies--gamedev-13535t)); Arkham crowds rarely strike together ([GDS](https://gamedesignskills.com/game-design/batman-arkham-combat/)).
- **Staggers:** Darktide per-breed thresholds + tuned stagger directions ([patch notes](https://darktide.gameslantern.com/news/nightmares-visions-early-balance-look-dev-blog-pt-2) **[UNVERIFIED detail]**); fodder staggers on anything, elites need heavies **[UNVERIFIED: common pattern]**. Specials spawned separately with audio cues ([PC Gamer](https://www.pcgamer.com/with-new-enemies-new-loot-and-mod-support-warhammer-vermintide-2-is-your-next-big-co-op-game)).
- **Telegraphs:** anticipation → strike → recovery, distinct per move, recovery = real punish ([DS3 anatomy](https://www.gamedeveloper.com/game-platforms/anatomy-of-an-enemy-attack-in-dark-souls-3) **[UNVERIFIED: not read]**; [Vossen](https://gamedeveloper.com/design/enemy-design-and-enemy-ai-for-melee-combat-systems)).
- **Reaction budget:** For Honor 400 ms attack ≈ 233 ms to react = hard ([timing](https://www.ubisoft.com/en-us/game/for-honor/news-updates/9OPowoU28h2YRO8zSvw5z/testing-grounds-how-attacks-are-changing), [input delay](https://www.ubisoft.com/en-us/game/for-honor/news-updates/4qgcoZf3m61lpWD8GlN4JO/input-delay-in-for-honor)).
- **Reading the player:** FromSoft reacts to animation start, still felt as cheating when instant ([PC Gamer](https://www.pcgamer.com/elden-ring-dataminer-explains-why-enemies-smack-you-when-you-reach-for-a-potion), [GamesRadar](https://gamesradar.com/heres-why-elden-ring-enemies-stab-you-every-time-you-try-to-heal)). Use human-like delay (~180–350 ms), facing+LOS gate, per-archetype probability; learnable, not random. Strong bots must be constrained to be fun ([La Forge](https://www.ubisoft.com/en-us/studio/laforge/news/6cY2C5m3H5RkFAAsiPYpRh/talk-at-cedec-joshua-romoff-talks-about-how-we-can-build-efficient-player-bots-using-deep-reinforcement-learning)). KCD/Mordhau bots: not researched **[UNVERIFIED]**.

| UE5 option | Verdict | Source / note |
|---|---|---|
| StateTree | **Use** per agent; already in `Build.cs` | [docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-state-tree-in-unreal-engine); BT-vs-ST perf conflicting ([forum](https://forums.unrealengine.com/t/statetree-performance-vs-behaviortree/2705328) **[UNVERIFIED]**) — measure at 60 agents |
| Behavior Tree | Viable, no reason over ST | [docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/behavior-tree-in-unreal-engine---overview) |
| Utility scoring | Inside ST for attack/move selection | replaces fixed patterns |
| GOAP / Smart Objects / EQS | No / later (camp) / on events only | — |
| Mass AI | **Not** for 20–60 melee goblins (need Actors, GAS, ragdoll) | [docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-mass-gameplay-in-unreal-engine), [forum](https://forums.unrealengine.com/t/mass-ai-entity/2164117) |
| Detour Crowd | **Use**; don't mix with RVO | [docs](https://dev.epicgames.com/documentation/unreal-engine/using-avoidance-with-the-navigation-system-in-unreal-engine), [forum](https://forums.unrealengine.com/t/detour-crowds-vs-rvo-avoidance/313908/2) |
| Montages + Motion Warping + notify states | **Target (A2/A3)**; blocked by A1 anim system | [docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/motion-warping-in-unreal-engine) |

**Co-op (project decision: server-authoritative, not optional):** AI controllers server-only, clients see CMC simulated proxies ([forum](https://forums.unrealengine.com/t/replicating-aicontroller/323196), [CMC net docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/understanding-networked-movement-in-the-character-movement-component-for-unreal-engine)). Director/tokens/StateTree server-only from day one; replicate combat phase + attack ID; enemy→player hits server-authoritative, player→enemy client-predicted + server-validated **[design choice, not sourced]**; slots/tokens per player. Lockstep alternative ([For Honor GDC](https://gdcvault.com/play/1024035)) rejected.

## 3. Recommended architecture

- `UAshenCombatDirectorSubsystem` (UWorldSubsystem, server-only): per-player attacker ring (N attack + M wait slots), per-player token pools (Light=1/Heavy=2/Special=3), later intensity pacing, debug draw + JSON telemetry.
- `AAshenAIController` thin → `UStateTreeAIComponent` (`ST_Goblin`, `ST_Rival`). C++ tasks: AcquireTarget, MoveToSlot, HoldWaitSlot, RequestToken, ExecuteAttack, ReactToHit, Retreat, Block (delayed), Feint. Evaluators: TargetInfo (delayed perception), SlotAssignment. Utility scorer picks attacks.
- `UAshenEnemyArchetype` (PrimaryDataAsset) replaces role switch + wave AI fields: attacks (clip, token cost, range, angle, cooldown, chains), stagger thresholds, reaction-delay distribution, aggression, spacing.
- **Poise/flinch budget lives on `UAshenCombatComponent`** (shared player + enemy), per-archetype policy: fodder always flinches; elites/rivals only on heavies/posture; after N flinches in a window → brief hyper-armour or combo-breaker (shove/backstep/dodge). Not AI-controller-only.
- Phase timing: A1 = authored per-clip timestamps (`Windup/ParryTell/Active/Recovery`) read against `GetActiveActionTime()` (`AshenAnimInstance.h:177`) at PlayRate 1.0; A2/A3 = montage notify states + WarpWindow ending at Active.
- Rivals: same tasks, `bUsesDirectorTokens=false`; all rivals in range may attack — fairness from telegraphs, delays, readable feints.
- **Delete when replaced:** `EAshenDuelAIState` switch, `ComputeAllyFlankSeparation`, `ApplyObstacleAvoidance`/`HasLowObstacleBetween`, unused `RetreatRecover`, silent anim fallback chain (→ Error), second `MaxWalkSpeed` writer, `LaunchCharacter` lunges + `AddActorWorldOffset` root motion (A2+), duel-wave AI fields, 1-tick-reaction test assertion.

## 4. Phased plan (small bisectable commits)

| Phase | Scope | Done when (headless) |
|---|---|---|
| **0 Instrument** | Telemetry: windup/ParryTell/Active start, attacker id, concurrent attackers, distance, move target; JSON soak export. | Baseline report for 5 hounds vs dummy. |
| **A1 Honest timing (pure C++, no AnimBP)** | Remove double windup scaling; stop sweep re-aim in Active; poise/flinch budget on `UAshenCombatComponent`; reaction delay + facing/LOS gate; phases from authored per-clip timestamps at PlayRate 1.0. | Lead time = authored ±1 frame; lateral-dodge dummy missed; light-spam bot can't chain > N flinches. |
| **A2 Anim foundation** | Minimal AnimBP (`DefaultSlot`) + `Montage_Play` + `UMotionWarpingComponent` on new goblin/rival rigs; enable MotionWarping; CMC root motion; notify-state phases. | Phases driven by notifies; no `AddActorWorldOffset`/`LaunchCharacter` in attack path. |
| **A3 Director + slots + tokens + goblin slice** | Director subsystem, goblin StateTree (approach → wait slot → token → attack → release → back off), Detour; goblin with stab, 2-hit flurry, leaping overhead (heavy token), shove; fodder no poise; dodge delay ~250–400 ms low prob. | ≤K token holders; min gap between attack starts; no shared slots; 0 stuck in 5-min soak; fodder light-interrupt ≥95%. |
| **4 Pacing** | Per-player intensity, off-screen wave/trickle spawns, relax windows. | Peak/relax cycles in trace; no in-frustum spawns. |
| **5 Rival 1v1** | No token cap; delayed reads, readable feints, punish real recovery only, block-chain lights, read stamina, remember favourite opener (`docs/vision/GAME_SYSTEMS_DESIGN.md` "Temperament and reputation"). | Delay percentiles match config; feint rate ≤ config; light-spam bot **loses**. |
| **6 Replication** | Server-only director/AI, replicated phase + montage, CMC root motion (built server-authoritative from A1 on, verified here). | Listen server + 1 client: montage start within one net update; per-player token invariant. |

## 5. Headless checks vs. owner judgement

**Agents can run (`-NullRHI`; proves logic/timing only):**
1. Token concurrency: 12 goblins, 120 s → max holders ≤ K, heavy ≤ H, per player.
2. Telegraph lead: `ActiveStart − ParryTellStart` = authored ±16 ms, from clip data/notify, not a code fraction.
3. Attack-start spacing ≥ configured gap (e.g. 0.35 s) per player.
4. Commitment honesty: dummy strafes 150 cm in 0.2 s pre-Active → lateral attack misses, wide sweep hits (per attack).
5. Spacing: inner ring mean ±15 cm of target; outer ring beyond reach; no capsule overlaps.
6. Stuck rate: 0% agents without slot progress > 3 s.
7. Reaction delay: rival block/dodge p10/p50/p90 match config; none < 150 ms.
8. Interrupts: light hit interrupts goblin windup, not brute heavy windup.
9. Flinch-lock: max consecutive flinches before enemy acts ≤ archetype budget; time-to-kill vs light-spam bot per type (bot loses to rival).
10. Fail loudly: missing clip/timestamps/notify/archetype → `Error` + test fail, no fallback.
11. Perf (rendered): 40 goblins in L_DungeonGym, AI+nav+traces ≤ 1.5 ms on i9-13900K **[target to be confirmed by owner]**.

**Only the owner judges in live PIE:** telegraphs readable in first person; swings look like where they hit / sidestep learnable; pack pressure fair without pile-ons (first goal: 8 goblins + 2 specials vs 1h sword + fireball/chill in L_DungeonGym); goblin personality (cowardly alone, bold in numbers); hit-reaction weight; duels tense, rivals smart not psychic, 3 rivals deadly-but-earned; pacing rhythm over 10 min; co-op playtest with a friend.
