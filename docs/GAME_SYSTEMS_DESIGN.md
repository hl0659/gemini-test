# Ashen Spire — Game Systems Design

Dec 5, 2026 · @Hayden Logan

## About this document

This is the running record of Ashen Spire's game and mechanical systems design. It grows as design sessions settle each system.

- **Decided** means Hayden confirmed it in a design session. It is still open to change after playtesting.
- **Proposed** means it was suggested and not yet confirmed. Proposed items are marked as such.
- **Open questions** are collected in the last section with the decision log.

The world premise, story spine and opening arc live in `docs/WORLD_BIBLE.md`. Combat inputs, the 10-stat model and class progression live in `docs/DESIGN_BIBLE.md`. This document covers the systems that make the world run: simulation, factions, guilds, rivals, crime, economy and discovery. Where this document conflicts with the bibles, the newer decision here wins until the bibles are updated.

The document runs in four parts, followed by the build order and open questions:

1. **Foundations:** vision, world premise, time and pacing, the simulation, information propagation.
2. **People and power:** rivals, factions, guilds, class-training guilds, crime, home and family, the Alter Ego, contracts and storylets, climber AI.
3. **The living world:** economy, crafting, housing, wilderness ecology, town life and weather.
4. **Dungeons, floors and bosses:** dungeons and the map, Spire Doors and biome bands, party size and floor bosses.

## Vision and systemic pillars

Ashen Spire's world should feel alive because it keeps moving, remembers what you did, and shows the results on screen. The player is the fastest-moving force in the tower, but never the only one.

### What "alive" means here

A living-world system earns its place only if it produces moments the player can see and act on. Target moments:

- You clear the bandits from a road, and weeks later the village at the end of it has new buildings and fuller shops.
- A climber from your own awakening cohort, whom you last saw as a rookie, shows up as an officer of a rival guild.
- Your guild leader, under pressure from a rising faction, quietly sells you out.
- News of a murder you committed reaches the next town before you do, or doesn't, because you got there first.
- A trade route you profited from closes as caravans catch on to the same price gap.

### Core design rules

1. **The simulation is the truth; what you see is drawn from it.** Caravans, bandits, shop stock, building quality and crowds are spawned from simulation values. They are not hand-placed set dressing.
2. **What you do to a spawned thing writes back.** Robbing a spawned caravan registers as a failed shipment in the simulation. Clearing a spawned bandit camp lowers that route's danger value.
3. **Cheap when nobody is looking.** Detail scales with distance from the player. Far-away floors run as numbers in a table.
4. **One information system serves everything.** Crime news, prices, rumors and guild news all travel the same way: carried by people, at the speed of people.
5. **Same rules for the player and NPCs wherever possible.** A player-led guild runs on the same simulation as an NPC guild. Reputation, succession and influence use the same formulas for everyone.
6. **Fast travel across a floor (working direction / maybe):** Leaning against ubiquitous fast-travel across a floor so information, trade, and crime have geography — not locked as a hard constraint.
7. **Neutral by default.** Guilds, factions and rivals start neutral. Hostility comes from something that happened in the world, not from a faction label.
8. **Tunable by running the world without the player.** The simulation stays separable from rendering so it can be run headless for years of game time and tuned on distributions (see Living world simulation architecture).

## World premise constraints

Every system must fit the world's two layers: a hidden training simulation underneath and a fully mythic fantasy on the surface. Full lore is in `docs/WORLD_BIBLE.md`; these are the rules that shape mechanics.

### The iceberg rule

- **Underneath:** the tower is a reinforcement-learning crucible run by unseen overseers to produce an optimal super-soldier. Floors are practice worlds. Player deaths are checkpoint rollbacks, and the death count is tracked for the ending.
- **On the surface:** pure myth. People speak of stone, blood, oaths, Ash, Cycles and faith. They believe an Architect built the Spire and that a Sovereign Wish waits at Floor 100.
- **Design consequence:** shortcuts in the simulation (reused NPC templates, floors simulated as numbers, the map artifact's readouts) are acceptable and can later become deliberate "cracks" that hint at the truth. Nothing on the surface uses sci-fi language.

### The church

- The Spire Church is sincere, not a villain faction. It mythologized the previous epoch's victor as the First Ascendant, a saint. **It never knew the First Ascendant was a multi-classer.** Nothing was scrubbed or hidden on purpose.
- `docs/WORLD_BIBLE.md` and `docs/DESIGN_BIBLE.md` currently say multi-classing was "scrubbed from scripture." That line should be updated to match this decision.
- Fanatics exist, including fanatic climbers and church-aligned climbers, but they are the sharp edge of the church, not the whole institution.

### The Spark and why class absorption is a sin

- Common knowledge: whatever turns a person into a climber (the Spark) is recycled when a climber dies. That is why new youths awaken every Cycle.
- People do **not** believe individual souls reincarnate. It is not mass reincarnation.
- When the player kills a climber and absorbs their class through the Multi-Class Relic, they take a shard of that Spark. To the church this is **theft from the cycle**: a future child may never awaken because the player holds what should have passed on.
- This makes the player a bit of a monster by the world's honest standards. Claiming "the saint did it too" is true but sounds like heresy.
- Whether the theft is literally true under the hood is optional. The Alter Ego can rationalize it, for example: "Would you rather bear the burden of that Spark yourself, or place it on the shoulders of the next unlucky child?"

### Respawn is a game convention

- Dying wakes the player in the last bed they slept in, with temporary physical stat loss and a soul fragment to reclaim at the death site (see `docs/DESIGN_BIBLE.md`).
- **The world does not react to the player coming back.** No system tracks or explains it to NPCs. The design deliberately avoids over-explaining a core game convention.

### Player uniqueness

- Only the player can hold two classes (Main + Subclass / multiclassing). Specializations and class pieces are acquired via three routes (killing a carrier, being granted a copy by a master, or rare dungeons — see `docs/SCOPE_DECISIONS.md`).
- The player's map artifact (see Dungeons, discovery and the map artifact) is the in-world reason the player outpaces a world that otherwise takes decades to advance.

## Time, calendar and pacing

The world runs on a short in-world year called a Cycle, so that a typical playthrough spans 3–5 Awakening cohorts while days still pass at a comfortable pace.

### Targets

| Measure | Target | Status |
| --- | --- | --- |
| Floor 1 to 100 with perfect knowledge, no stat-check walls | About 200 hours | Decided |
| Typical first playthrough | 600–1,000 hours (3–5x perfect-knowledge time) | Proposed estimate |
| Awakening cohorts seen in a typical playthrough | 3–5, aiming for about 4 | Decided |
| Time for the world to clear the tower with no player | Decades, possibly centuries | Decided |
| Starting village to Floor 1 Spire City | 12 in-game hours, dawn to dusk | Decided |
| Real time per in-game day | About 1–1.25 hours | Proposed |
| Cycle length | 180 days: 4 seasons of 45 days | Proposed |

### The Cycle calendar

- The world bible already has people speaking of "Cycles," and floors have artificial skies, so the calendar does not need to match Earth's.
- One Awakening Day per Cycle, when that Cycle's 18-year-olds awaken.
- At about 1–1.25 real hours per day, one 180-day Cycle is roughly 180–225 real hours, so a 600–1,000 hour playthrough covers about 3–5 Cycles, matching the cohort target. Players who go far beyond that simply see more cohorts and an older world.
- In-world, "decades" of history still read as long, because a Cycle is the unit people count in.

### Why cohorts matter

- **Your own cohort is the Rival system's starting cast.** The youths who awaken with you begin as peers and become guild officers, rivals or corpses over the playthrough.
- **Later cohorts raise the stakes.** Children from your home village awaken while you are hunting climbers for their classes.
- **Cohorts refill the class pool.** Each Cycle brings new climbers, so class hunting never runs dry, but every kill still removes a named person.

### Travel scale

- The 12-hour dawn-to-dusk trip from the starting village takes about 30–40 real minutes at the proposed day length.
- That represents roughly 60 km of fiction distance, built as a few real kilometers with time compression doing the rest.
- The prologue trip (with one parent and the season's testing cohort) is the natural place for raw, pre-awakening combat, such as a road ambush.

### Pacing consequence

Because the world alone takes decades to push floors, **the player is the main engine of floor progress.** Inside one playthrough, the world feels alive mostly through politics: guilds rising and collapsing, influence shifting, rivals growing and leaders falling. NPC floor pushes are rare, major events.

## Living world simulation architecture

The world advances without the player, at a pace tuned so the tower takes decades to clear alone. The simulation runs in tiers of detail and stays separate from Unreal's rendering so it can be tuned offline.

### Simulation vs. presentation

- The **simulation layer** holds the state of the world as data: settlements, routes, factions, guilds, named NPCs, facts in circulation, dungeon status, floor frontiers.
- The **presentation layer** reads that state and spawns what the player sees near them: caravans, bandit camps, crowds, shop stock, building variants.
- Spawned objects are **tokens** of simulation events. Whatever happens to a token is reported back (a robbed caravan becomes a failed shipment, a cleared camp lowers route danger).

### Levels of detail

| Tier | Where | What runs | Update rate |
| --- | --- | --- | --- |
| Full | The player's surroundings | Full agents, AI, combat, perception, schedules | Every frame |
| Coarse | The rest of the player's current floor | Named NPCs follow coarse schedules; encounters and outcomes resolve by weighted dice rolls | Every few in-game minutes to hours |
| Abstract | Other floors | Each guild and settlement is a row of numbers (strength, morale, frontier floor, roster of named members, prosperity, supply) | Once per in-game day |

Unnamed people are never simulated as individuals at the coarse or abstract tiers. Population is a number, and visible villagers are spawned from it like caravans.

### What the world does without the player

- Guilds clear dungeons, claim resource sites, gain and lose members, and push the frontier.
- NPC guilds can solve Spire Door mysteries and open new floors, at a rate that makes full clearance take decades or centuries without the player.
- Factions gain and lose influence per settlement.
- Guilds rise, collapse, merge and change leaders.
- Named climbers level up, die, switch guilds and form feuds.
- Settlements grow or decline with trade, safety and investment.

### Headless tuning (Monte Carlo)

- Because the simulation is separate from rendering, it can run headless, simulating years of game time in seconds, thousands of times with different seeds.
- That gives distributions instead of guesses: when Floor 3 typically opens, how often a top guild collapses, how fast the named-climber population thins, how often towns change prosperity tier.
- Rates (dungeon discovery, door-mystery solving, guild collapse, faction drift) are tuned until those distributions look right.
- **Engineering rule:** keep the world simulation in plain C++ data structures with no dependency on actors or the game thread, so it can be stepped from a test harness or command-line tool.

### Persistence

- The save stores the simulation state plus deltas for hand-authored places (in line with the existing seed + delta save plan).
- Spawned presentation tokens are not saved; they are re-spawned from simulation state on load.

## Information propagation

One system carries all knowledge in the world: crimes, prices, rumors, guild news and discoveries spread as discrete facts carried by people. Building this once gives crime, trade and politics their geography.

### Facts

A fact is a small record:

| Field | Example |
| --- | --- |
| What | Murder; price of iron; guild leader died; new dungeon found |
| Who | Victim, suspect, or the goods and settlement involved |
| Where and when | Mill road, day 14 of the Thaw season |
| Detail level | "A stranger in a grey cloak" vs. "Hayden of the Ashen Hand" |
| Confidence | Witnessed, heard secondhand, rumor |
| Carrier list | Which named NPCs or settlements currently hold it |

### How facts spread

- **Near the player:** individual NPCs hold facts and react to them (refuse service, call guards, gossip, warn their guild).
- **Off-screen:** facts move between settlements as numbers along routes, at the speed of travelers and caravans.
- **Carriers:** witnesses, travelers, caravans, guild channels and merchant couriers. Merchant couriers constantly carry price information between towns (see Economy).
- **Decay and distortion:** secondhand facts lose detail and confidence as they travel. A clear description becomes "someone killed a man near the mill."

### What the player can do

- **Outrun news:** reach a town before the fact does.
- **Intercept carriers:** stop a witness or courier from arriving.
- **Suppress or redirect:** bribe, intimidate, plant a false rumor.
- **Remove evidence:** if no witness and no body exist, no fact is created at all.

### Systems that use it

| System | Facts it uses |
| --- | --- |
| Crime | Witness reports, missing persons, discovered bodies, suspects |
| Economy | Prices and supply in other towns, shipment losses |
| Factions and guilds | Leader deaths, betrayals, frontier progress, scandals |
| Rival system | What rivals know about the player and each other |
| Discovery | Newly found dungeons and resource sites |

## Rival system and named climbers

Other climbers are persistent, fully fleshed named people who live, climb, feud and die whether or not the player meets them. They are neutral toward the player until something in the world makes them otherwise.

### Naming and legal note

- Call this the **Rival system**. Do not call it a "Nemesis system" in docs, UI or marketing.
- Warner Bros. holds a US patent on Shadow of Mordor's Nemesis system, filed in 2016, granted February 2021 and running to about August 2036. Build the Rival system from this game's own rules, not as a clone of Mordor's orc hierarchy. Have a lawyer review before release.

### Who is named

- **Points-of-interest climbers** are persistent named NPCs.
- **Strong guilds have more named slots.** Higher-ranking guilds attract higher-ranking climbers and get more of the world's named-NPC budget.
- **The population concentrates over time.** As floors are pushed and the weak die, a larger share of all climbers are named, so named climbers must be fully fleshed out.
- **Your own Awakening cohort** is seeded as named climbers, giving the player a personal starting cast (see Time, calendar and pacing).
- Town service NPCs (blacksmith, general goods and so on) can also be named; see Economy.

### What a named climber has (proposed)

- Main class (NPCs hold one class only), level and combat profile
- Guild, rank and home settlement
- Temperament values, such as piety vs. ambition and caution vs. aggression
- Personal memory of notable events with the player (see Factions, influence and reputation)
- Goals: climb, gain rank, get rich, avenge someone, serve the church
- Relationships with other named NPCs

### What they do

- Clear dungeons, join pushes, change guilds, gain levels and die.
- Form and act on feuds, alliances and grudges with each other and with the player.
- Show up in the player's path through schedules, contracts, dungeons and guild business, not only scripted encounters.

### Class & specialization acquisition

- Specializations/classes are acquired via three routes: **killing a carrier** (absorbing their piece), being **granted a copy by a master**, or **finding a piece in rare dungeons** (see `docs/SCOPE_DECISIONS.md`).
- When the player uses the kill route, that absorption permanently removes a named person from the world.
- New Awakening cohorts each Cycle refill the pool.

## Factions, influence and reputation

Every faction holds a share of influence in each settlement, and that share rises and falls with events. The player's standing is tracked at two levels: a number per faction and personal memories held by named NPCs.

### Factions

| Faction | Role |
| --- | --- |
| Floor 1 provisional government | Law inside Spire City walls; Awakening intake; little power beyond the walls |
| The Spire Church | Faith, the First Ascendant, the Spark cycle; sincere, with a fanatic fringe and its own climbers |
| Climber guilds | The true power on the frontier; each guild is its own faction |
| Merchant and caravan guild(s) | Trade, shops, couriers; named town merchants belong here |
| Mages' guild (scholarly and arcane) | Magic teaching, Essence ranks and research; class training for casters |
| Arena guild | Fame, coin and spectacle; class training for martial classes |
| Thieves' guild | Class training for rogue types; black markets, fences and criminal contracts |

### Influence

- Each settlement tracks an influence share for each faction present.
- Shares shift with events: sermons, a church climber's success, scandals, guild victories or collapses, trade booms, exposures of the player.
- Influence decides whose rules apply in practice, which services are available and how named NPCs weigh decisions about the player.

### When a leader sells you out

A guild leader (or any named NPC with power over the player) runs a simple calculation:

```latex
\text{Betray if } \; \text{Influence}_{f} \times \text{Exposure}_{g} \times w_{\text{piety}} > \text{Value}_{\text{player}} \times w_{\text{ambition}}
```

- Influence of f is the local strength of the faction the player has angered (the church after exposure, or a rival guild that wants the player dead).
- Exposure of g is how much the guild stands to lose by sheltering the player.
- Value of the player is their power plus what they have earned the guild.
- The piety and ambition weights come from the leader's temperament. A pious leader sells you out sooner; a profit-driven leader holds on longer.
- The player can see the pressure build and respond: earn more for the guild, change guilds, undermine the hostile faction, or remove the leader.

Example: a profit-driven guild leader happily shelters a dual-classer, until church influence in the guild's home city grows enough that the guild is branded heretical. Then the leader turns the player over.

### Reputation

- **Faction standing** is a number per faction. It spills over one step to that faction's allies (positive) and rivals (negative). Spillover is damped so one action cannot cascade across a whole floor.
- **Personal memory** is kept for named NPCs only, as a short list of notable events rather than a number: "saved my life," "killed my brother," "ignored my summons."
- Guilds are neutral to each other by default unless directly opposed in morality. Feuds and alliances come from events.

## Guilds

A guild's tier is set by the floor its front line fights on, and that one number drives its housing, gear, prestige and recruiting pull. The player's own guild runs on the same simulation as every NPC guild.

### Tiers and housing

- **Frontier floor** is the defining number for a guild.
- Every guild has housing, from a dingy wooden barracks in the slums for a guild stuck on Floor 1, to massive guild halls spanning several floors for the top guilds.
- Housing is the visible proof of tier: the player can tell a guild's standing by walking into its hall.
- Gear quality follows the same ladder, because stronger guilds clear harder dungeons.

### What membership gives

- Housing
- Contracts
- Gear
- Allies

### What membership costs

- **Summons to the front.** A member living comfortably on Floor 10 can be called up to a push on Floor 12. Refusing costs standing with the guild.
- **Dues** as a cut of loot (proposed).

### Ranks and succession

- Members can climb the guild's internal ladder to officer and leader.
- Each guild has a **succession rule** as part of its culture:

| Succession rule | How the seat passes | Can you take it by force? |
| --- | --- | --- |
| Appointed | The leader names an heir, usually the vice leader | Only covertly, such as a hidden dagger |
| Elected | Officers vote | Only covertly, plus you need the votes |
| Challenge | Open combat for the seat | Yes, openly; murderous guilds only |

- Most guilds do not accept "I killed the leader, so I lead now." Only murderous guilds work that way.
- A covert killing to inherit the seat ties into crime: investigators ask **who benefits**, and the heir is the first suspect (see Crime and punishment).

### Player-led guilds

- If the player can inherit a guild, founding one uses the same system minus the starting members.
- The player's guild runs on the **same simulation** as NPC guilds. The player sets a small number of policies:
  - Promote and demote members
  - Send specific members to discovered dungeons
  - Recruitment, loot cut, which floor to push, culture and succession rule (proposed)
- Players can run their guild into the ground if they lead badly.
- Proposed gates for founding: a charter fee, a hall and a minimum membership.
- Build order: last, after NPC guilds work. Design the data now so "leader is the player" is just a field.

## Class-training guilds

The Arena guild, the mages' guild and a thieves' guild exist mainly so early players can build up their class without climbing. They are civic institutions, separate from the climber guilds that push floors.

| Guild | Serves | Notes |
| --- | --- | --- |
| Arena guild | Martial classes | Fame, coin and spectacle; not a place to farm classes |
| Mages' guild | Caster classes | Teachers for Essence ranks and spellcraft |
| Thieves' guild | Rogue-type classes | Also the home base of the villain path: black markets, fences, criminal contracts |

The resemblance to Skyrim's guild set is acknowledged and accepted.

## Crime and punishment

Crime is news, not a bounty number: a crime creates facts held by witnesses, and the player is wanted only where those facts have arrived. The player can be as villainous as they like; the cost is being shut out of the services ordinary people use.

### Why crime systems usually fail

- **Psychic guards:** one witness and the whole region knows instantly.
- **Witnesses as an on/off switch:** kill the witness and the crime disappears.
- **Punishment as a gold tax or skipped time:** neither is gameplay.
- **Crime as a number:** a bounty rises and falls and nothing else in the world changes.

### How crime works here

1. **A crime creates facts, not a bounty.** Each witness holds a fact with a level of detail. It spreads through the information system (see Information propagation).
2. **Killing a witness changes the crime instead of erasing it.** Two people not coming home becomes a missing-persons story. It is vaguer but still spreading.
3. **Bodies are evidence.** Hiding a body, dumping it in a dungeon or making it look like a monster kill is gameplay. A carefully planned murder with cleanup is fully possible: no witness and no body means no fact.
4. **Investigators ask who benefits.** When someone powerful dies suspiciously, heirs and rivals are suspected first. This is one cheap rule, not detective AI.
5. **Jurisdiction decides what happens next.**

### Jurisdictions

| Authority | Where it applies | Crimes it cares about | What it does |
| --- | --- | --- | --- |
| City law (Floor 1 provisional government) | Inside city walls | Assault, theft, murder, trespass and breaking in, unregistered climbing | Fines, penal conscription, branding and exile |
| Guild code | Wherever guild members are | Killing or robbing members, contract breaking, poaching claimed ground | Expulsion, vendetta, hunters sent after the player |
| Church law | Wherever church influence is strong | Heresy (stealing Sparks through class absorption), desecration | Denying services, branding as heretic, pressure on guilds and leaders |
| The frontier | Outside walls and guild claims | Mostly nothing | The city takes little notice of climber deaths out here, but a victim's guild still notices a missing member |

The player starts as an unregistered Rogue Climber, so the city has a mild reason to care about them from day one.

### Punishment

| Severity | Sentence |
| --- | --- |
| Minor | Fine, confiscation of stolen goods |
| Serious | Jail (escapable) or penal conscription: sent under guard to a forward camp to work off the sentence on dangerous frontier duty |
| Worst | Branding and exile from the city |

- Penal conscription fits the world bible's "frontier cannon fodder" idea and turns punishment into gameplay. Escaping it is also gameplay.
- Execution is not part of the design.
- Status: punishment tiers are proposed. Hayden described this area as unresolved.

### The villain path

- Fully supported. No crime count locks the player out of the game.
- Criminals lose access to normal services: shops, guild contracts, church services.
- Instead they use black markets, fences, frontier camps and criminal contacts. Floor 1's government has little reach beyond its walls, so the frontier naturally hosts this economy.

### Crimes covered

- Assault, theft and murder are the core crimes.
- Trespass and breaking in, unregistered climbing, guild-code violations and heresy are covered by their jurisdictions above.
- **Smuggling is not** part of this design. Licensing traders and treating unlicensed trade as smuggling was proposed and rejected.

## Home village and family

The home village stays mostly the same and changes slowly over the Cycles. Random simulation events cannot destroy it, but the player's enemies can deliberately reach the player's family.

### Slow change (proposed)

- Prosperity drifts with the region; a new building goes up now and then.
- Parents age a little across Cycles.
- Younger children grow up, and some awaken in later cohorts.
- Childhood friends who stayed home live their lives there (see Contracts, storylets and authored content).

### What protects it, and what doesn't

- **Protected from chance:** overflows, bandits, predators and other random simulation events can threaten the village but cannot raze it or kill the player's family.
- **Not protected from enemies (decided):** a guild the player betrayed, a vendetta, or a church fanatic can deliberately target the family.
- Proposed guardrail: such threats are telegraphed through the information system (rumors, a warning from a villager, the Alter Ego noticing something), so the player has a window to respond. Family deaths are never sudden and unannounced.
- **The family always stays in the village** (decided). The player cannot relocate them. Responses to a threat are to intercept it, guard the village, deal with the enemy directly, or invest in the village's safety (proposed: hired guards or defenses funded by the player).

### News reaches home (proposed)

- The information system carries the player's deeds home: rising in a guild, a famous kill, and also crimes and rumors.
- Visits home play differently depending on what the family has heard.

### Investing in home (proposed)

- Fund building magic for the village, buy the parents a better house, clear the roads around it.

### Family storylets

- A parent's birthday, a sibling's Awakening, the parent who walked home alone after the intake finally saying what they could not then.

## The Alter Ego as a system

The Alter Ego talks often, reacting to what the player and the simulation do, and his bond level with the player sets how much he says and what kind of things he says. His story beats are authored; his everyday commentary is systemic.

### Bond shapes his voice

| Bond | How often he talks | Tone and content (proposed) |
| --- | --- | --- |
| High | Most often | Candid; shares memories of his own climb, including useful hints such as a hidden room or a boss's habits; eventually confesses the truth about his death (see `docs/WORLD_BIBLE.md`) |
| Middle | Often | Opinionated companion; comments on kills, guild leaders, places and choices |
| Low | Less often | Cutting, sullen or manipulative; pushes the player toward the climb and toward what he wants |

### What he reacts to

He hooks into the same events the simulation and the information system already produce:

- Class absorptions and kills
- Guild events: promotions, summons, betrayals, leader deaths
- Visits home and to childhood friends
- Dungeon hearts (destroy or keep alive), hidden rooms, bosses
- Church encounters and talk of the First Ascendant, which is him
- Long stretches of time spent not climbing

### What moves the bond

Both dialogue choices and the player's actions move the bond (decided). How he reacts to an action depends on the current bond, so the same behavior can read differently as the relationship changes.

- **Low bond:** he treats the player as a vehicle to his Wish. Long breaks from climbing, sparing rivals and going home irritate him.
- **High bond:** he does not resent downtime. Proposed: he enjoys it in his own way. He lost his body, so fishing, a good meal or an evening at home is the closest he gets to living again. Downtime at high bond can deepen the bond rather than strain it. At high bond he may even urge the player to rest, the opposite of his low-bond impatience: "Aren't you tired? The Spire isn't going anywhere. It's okay to rest."
- Proposed actions he cares about either way: class absorptions, bold or cowardly choices in a fight, how the player treats childhood friends, what the player says about the First Ascendant.

### Production

- Many lines are needed across bond levels and event types. Draft them with dev-time LLM assistance, then review and edit (see Contracts, storylets and authored content).
- Bond-gated storylets carry his major arc beats.

### Open

- The exact list of actions that move the bond, and by how much at each bond level.
- How deep his memories of the previous climb go and what he can be right about. He does remember (decided). Proposed model: what persists across the reset (the Spire, each floor's broad theme, the kinds of Spire Door mechanisms, major landmarks) he remembers correctly; procedural content (dungeon layouts, loot, exact locations) has changed, so he is sometimes confidently wrong. Those errors are also a small crack in his "I remade the world" story.

## Contracts, storylets and authored content

Almost all side content comes from the simulation, because one developer cannot hand-write quests at this scale. Hand-authored work is limited to the Alter Ego arc, the Spire Door mysteries, and short conditional scenes (storylets) for a small cast of anchor characters.

### Contracts from the simulation

Every problem the simulation produces can become a job with real names, places and stakes.

| Template | Example source in the simulation |
| --- | --- |
| Clear | An overflowing dungeon raising route danger |
| Hunt | A named climber with a guild vendetta against them |
| Escort | A caravan on a dangerous route |
| Retrieve | Loot from a dead party's corpses in a dungeon |
| Deliver | Supplies for a frontier camp short on food |
| Investigate | A missing guild member or a suspicious death |

- Contracts are posted on settlement boards, issued as guild orders, or requested by named NPCs.
- **Completion writes back.** Clearing the overflow lowers route danger; failing the escort loses the shipment.
- Skyrim's radiant quests felt hollow because they came from nowhere and changed nothing. These contracts have causes in the world and consequences in it.
- Target: about a dozen contract templates.

### Anchor characters

Guilds are generated, so storylines cannot be written per guild. Instead, a small hand-authored cast is placed into the generated world:

- **Strong named guild leaders:** a few authored personalities who run generated guilds. Which guild each leads, and how it fares, comes from the simulation.
- **Childhood friends:** an authored cast from the player's starting village: two or three who awaken in the player's cohort and become climbers, and a couple who stay ordinary villagers back home. Where they end up (which guild, what rank, alive or dead) comes from the simulation.

### Storylets

Anchor characters get **storylets**: short authored scenes with conditions on simulation state, instead of fixed quest chains. Wildermyth and Fallen London use this approach.

- Example: "a childhood friend is promoted to officer" fires when the simulation promotes them, in whichever guild they joined.
- Example: "a childhood friend asks for help" fires when their guild is losing a push or they are wounded in a dungeon.
- Example: "a guild leader makes the player an offer" fires when the player's value to that guild crosses a threshold.
- Each storylet is small, written once and reusable across very different playthroughs.

### LLM use: development time only

- **No LLM at runtime.** Decided.
- At development time, an LLM mass-produces text for review: contract descriptions, NPC barks, dialogue variants for dungeon encounter templates, rumor lines, storylet drafts.
- Rule: the simulation decides what happens; generated text only phrases it.

## Climber combat AI

All humanoid climbers share one combat AI, driven by data: their class kit, their temperament and light memory of the player. Most NPC fighting never needs AI at all, because fights away from the player resolve as simulation dice rolls.

### Where AI is actually needed

| Situation | How it resolves |
| --- | --- |
| NPC parties clearing dungeons or hunting, away from the player | Dice rolls in the simulation (see Shared dungeons) |
| NPCs fighting monsters near the player | Full AI, simpler tactics |
| NPCs fighting the player | Full AI with temperament and memory |

This keeps the hard AI problem to one case: a climber fighting near or against the player.

### One AI, many fighters (proposed architecture)

1. **Same combat system as the player.** NPC climbers use the same `UWeaponDataAsset` combo graphs, the same class skills and the same GAS abilities as the player. One combat codebase, one set of animations per weapon.
2. **A tactics layer picks what to do.** Utility scoring chooses between options such as press, guard, punish, use a skill, reposition, retreat and call allies, based on the situation.
3. **StateTree executes** the chosen tactic (UE 5.8's StateTree is already in the project).
4. **Class kit** decides which options exist and how they are scored: a Knight scores shield bash and pressing high; a Duelist scores waiting and punishing high.

### Temperament and reputation

- Temperament values (aggression, patience, caution) adjust the tactic scores, so two Knights fight differently.
- Light memory: a rival who has fought the player before can remember the player's favorite opener or habit and bias their guard against it.
- Reputation can change behavior before the fight: a feared player may make weaker climbers flee or surrender.
- Skill tier per NPC sets reaction speed and how well they read the player, in line with the no-fake-level-scaling rule in `docs/DESIGN_BIBLE.md`.

### Team fighting (proposed)

NPC parties that the player can see must fight as a team and move through procedural dungeons convincingly. Good AI makes or breaks the game, so this is a first-class system.

- **Squad coordinator.** Each party has a shared blackboard above the individuals: current target priorities, formation, who is holding the line, who is hurt.
- **Roles.** Each member takes a role from their class kit: frontliner, flanker, ranged or caster, support.
- **Attack tokens.** Only a set number of fighters engage one target at once, which keeps fights readable and stops everyone piling onto one enemy.
- **Focus and protect.** The coordinator can call focus on a dangerous enemy or have a frontliner cover a wounded ally.
- **Barks announce intent.** "Flanking left!", "I'm hurt, cover me!", "Pull back!" F.E.A.R. showed that audible intent makes AI read as far smarter than it is.
- **Tactical positions** come from UE's Environment Query System (EQS): flanking spots, choke points, places to fall back to.

### Pathfinding in procedural dungeons (proposed)

- **Two levels.** The dungeon generator's room graph handles long-range routing (which rooms, in what order). The navmesh handles movement inside and between rooms.
- **Runtime navmesh.** Procedural interiors need navmesh built at load or around active NPCs (nav invokers).
- **Traversal.** Climbing, mantling, jumps and levitation are navmesh links that only NPCs with that ability can use.
- **Smart Objects** (UE 5.8) for doors, levers, chests, traps and campfires, so NPCs interact with dungeon features the same way everywhere.

### Safety nets

- **When unseen, the simulation takes over.** A party that gets stuck or falls behind while out of sight drops back into the abstract simulation and continues as a record. Failures the player cannot see are free to hide.
- **Automated AI testing.** Run NPC parties through generated dungeons headless and record stuck rate, death rate and time to clear, in the same spirit as the Monte Carlo world tuning. Fix what the numbers flag before players ever see it.

### Build order (proposed)

- Build the shared AI on the existing Stage 1 greybox enemy roles (RivalSwordsman and the others in the mini-dungeon), then add class kits one at a time as each class graduates through the Gauntlet.

## Economy

The economy is simulated in the background, and that simulation spawns the visible commercial life the player walks through. The player can see poverty or success directly: building quality, bandit activity and the goods on shelves all come from the same numbers.

### Goods model: category × tier

The simulation tracks goods as a category and a tier, not as individual items (decided). There are 10 tiers, one per biome band, because each band introduces its own materials.

| Kind | Categories (proposed) | Tiered? |
| --- | --- | --- |
| Staples | Staple food (grain, bread, common livestock), stone | No: what feeds and builds every settlement |
| Tiered materials | Ingredients (exotic meat and produce), wood, ore and metal, gems, leather and cloth, reagents, monster materials, monster cores, arms and armor | Yes: tier 1–10, one per biome band |
| Unique items | Named dungeon loot, relics | Outside the system; priced by hand or rarity |

**Food is tiered (decided).** Meat from a Floor 60 beast should do extraordinary things when cooked. Proposed split: **staple food** stays untiered and is what populations eat, so supply lines and shortages still work on calories; **ingredients** are tiered and feed the cooking system's effects.

### Production

Every good comes from a specific kind of source, and raw materials require an extraction camp at a resource site (decided).

| Goods | Source |
| --- | --- |
| Staple food | Farms and villages, scaled by population and safety |
| Wood, metal, gems, stone | Extraction camps (mines, logging camps, quarries) at resource sites: dead dungeons and natural deposits |
| Monster materials, monster cores, ingredients | Living dungeons and the wilderness ecology, by hunting |
| Arms, armor, leather and cloth | Made goods: smiths and workshops process raw materials |

### Extraction camps and guild supply chains

- Wood, metal, gems and stone require a **camp** at the resource site. Without one, the resource sits untouched.
- **Guilds can set up camps** to pull resources from the frontier and process them into gear for their own members, provided they have the personnel to run it (decided).
- A guild that runs its own chain (camp, haulers, smiths) equips itself better and depends less on the merchant guild, which feeds directly into guild strength in the simulation.
- Proposed consequences: camps need food and protection, so they create supply contracts; they are targets for bandits, overflows, monsters and rival guilds; and the merchant guild may compete for the same sites.
- Player-led guilds can build supply chains the same way.
- **Laborers are a number; craftspeople are the bottleneck (decided).** Miners, loggers and haulers are hired for wages from the population and are never scarce, only costly. Craftspeople are named NPCs and scarce: a master smith who can work high-tier metal is rare, and guilds compete to recruit, poach or protect them. Losing one badly hurts a guild.

**One new material per category per tier (decided).** Each biome band introduces exactly one signature material in each tiered category, so a category and tier together name one material. Example for a volcanic band: ashen wood, volcanic steel, rubies.

- **Item price** = the item's base value (set by its tier) × the local price index for its category at that tier. When tier 1 arms are scarce in a town, every sword, axe and helmet of that tier costs more at once.
- **Sparse tracking.** A settlement only tracks the tiers present in its market: its own band's tier plus anything traded down from above. Most category × tier cells are empty, which keeps the simulation cheap.
- **The tower's trade shape falls out of this:** high-tier goods flow down as rare, expensive imports; staples flow up to feed the frontier; price gaps between floors fuel trade.

### Settlements and routes

| Element | Simulation values |
| --- | --- |
| Settlement | Prosperity, safety, population (a number), supply per goods category, faction influence shares |
| Route between settlements | Traffic, danger |
| Goods categories (proposed) | Category × tier (see Goods model) |

**Spawners read these values:**

- Caravans appear in proportion to route traffic.
- Bandit camps appear in proportion to route danger.
- Shop stock follows local supply.
- Building variants (shabby, decent, fine) follow prosperity.
- Visible townsfolk are spawned from population.

**Spawned things write back.** A caravan is a token of a shipment the simulation already counted. If the player robs it, the shipment fails, supply at the destination drops and prices there rise. If the player clears a bandit camp, route danger drops, traffic rises and prosperity follows. Spawned commercial activity has a small direct effect; the economy itself happens in the background.

### The loop the player sees

Clear the road, and weeks later the village at the end of it looks better. This is the main "the world is alive" payoff of the economy.

### Settlement specialization

- Settlements produce different goods, which creates the price gaps that trade feeds on.
- **Resource towns grow around cleared dungeons.** A cleared dungeon with resources becomes a claimable site. A guild or the merchant guild claims it, and a town (for example, a mining town) grows around it. Clearing dungeons literally builds the economy.
- **The same logic works between floors.** Each floor's biome determines what it produces. Higher floors yield rarer materials that trade down; lower floors feed the frontier.
- **Frontier supply lines.** Expedition camps pushing a new floor depend on food and goods from settled floors below. The player can profit from that chain or cut it.
- **Spire transit is a chokepoint (proposed).** Whoever controls passage through the Spire between floors controls inter-floor trade, which makes it something factions contest.

### Buyers and prices

- **Each buyer has their own demand and capacity per good.** A blacksmith might take three swords; a guild quartermaster thirty. Each recovers over days.
- Selling 500 swords to one blacksmith does not work. Selling them across ten guilds and merchants does.
- Local prices are damped and recover over time, so one big sale does not crash a floor's economy.

### Price information and trade

- Trade should emerge from the simulation without a dedicated trading system, provided that settlements specialize, moving goods costs time, carrying capacity and route danger, and NPC caravans compete.
- **The player only knows prices where they have been** or where news has reached them.
- **Merchant couriers** constantly carry price information between towns through the information system. NPC caravans act on it and slowly close price gaps, so a profitable route is a window that eventually closes. Beating the couriers takes smart play.
- Hayden is fine with the player becoming very wealthy. Currency is limited or backed, so concentrated wealth has real effects on the economy, good or bad.

### Currency

Status: two-tier model proposed, combining Hayden's suggestion of minted metal from Floor 1 and monster cores.

| Currency | Source | Used for | Behavior |
| --- | --- | --- | --- |
| Coin (minted metal) | Minted only on Floor 1 | Daily life: food, rent, wages, common goods | Supply limited by mining and the mint; whoever controls the mint holds real power |
| Monster cores | Harvested from monsters, mostly by climbers | Climber trade, high-value goods, fuel for enchanting and building magic | Consumed when used as fuel, which removes them from circulation |

- **The exchange rate floats.** A big frontier push floods the market with cores and their value drops against coin.
- **On the frontier, coin is scarce** because it all comes from Floor 1, so cores become the working currency there.
- Hoarding by the player or a guild has real deflationary effects locally.

### Ownership and investment

- The player can buy stakes in businesses, such as a mill or a caravan company, which pay out based on how the simulation is doing.
- Robbed caravans and dangerous routes cut that income, which gives the player a reason to care about route safety.

### Named merchants

- As towns develop, they gain more named, saved NPCs, but only key service roles: blacksmith, general goods, a reagent or potion seller and similar.
- Named merchants belong to the merchant guild, so standing with that guild affects every shop at once.
- A smith's skill tracks the town's prosperity: a rich city has a master, a poor village has a hack (see Crafting, commissions and survival).

### Building magic

- Relatively expensive, one-use magical items can restore or build structures.
- They let towns visibly improve over weeks or months instead of years.
- A settlement saves up prosperity and buys one; the player can also fund one for a town they care about.
- They are also a sink for wealth and monster cores.

### Visual changes

- Prosperity tiers change rarely.
- Building swaps happen when an area unloads, never in front of the player.
- Modular architecture kits provide shabby, decent and fine variants cheaply.

## Crafting, commissions and survival

The player gathers materials but does not do full crafting: gear comes from dungeons and from commissions placed with named craftspeople. Light field crafting covers bandages and cooking.

### Why not full crafting

- The gear ladder is "harder dungeons yield better gear." Full player crafting competes with that ladder.
- Full crafting carries heavy UI and balancing costs.
- Commissions keep the gathering loop and feed the economy instead.

### Commissions

- The player gathers materials: monster parts, ores from frontier floors, dungeon relics, monster cores.
- Named smiths and enchanters make or upgrade gear from those materials for a fee.
- **A craftsperson's skill tracks the settlement's prosperity.** Rich cities have masters; poor villages have hacks. Investing in a town can raise the quality of its smith.
- Rare high-floor materials trade down through the economy, so lower-floor smiths can occasionally work with them.
- Standing with the merchant guild affects access and price.

### Field crafting

| Item | Status | Notes |
| --- | --- | --- |
| Bandages | Decided | Simple field healing |
| Cooking | Decided | Ties into food supply and the camp and prepare-at-home loop |
| Potions | Not player-crafted | Bought from named sellers or found |

### Open

- Exactly what cooked food does (buffs, regen, stamina) and how deep the cooking system goes.

## Housing

Living on Floor 1 for a long stretch is an option, never a requirement. Players buy houses; there is no home builder.

- **Buying houses** is the housing system (decided).
- **No home or camp builder.** `docs/WORLD_BIBLE.md` mentions a modular snap camp/home builder; that should be removed to match this decision.
- **Inn rooms and camp bedrolls stay**, because death wakes the player in the last bed they slept in.
- **Guild housing** comes with membership (see Guilds).

### Proposed details

- House prices follow the settlement's prosperity, so a house in a booming town costs more and a rundown village is cheap.
- A house provides a bed (the respawn point), storage, and a rest point for swapping class loadouts.
- Houses may be available in villages and towns on any opened floor.

## Wilderness ecology

The wilds outside dungeons have their own living monster populations that migrate with the seasons, grow when left unhunted, and can produce named beasts. Like the rest of the simulation, populations are numbers until the player is nearby.

### How it works (proposed)

- **Populations are numbers per species per region.** Visible packs and lone beasts are spawned from those numbers near the player, like caravans.
- **Predators and prey affect each other** through a simple capped model: more prey supports more predators, and too many predators thin the prey.
- **Seasonal migration.** Species shift between regions with the four seasons of the Cycle, so a road that is safe in one season can be dangerous in the next.
- **Hunting pressure.** Kills by the player, NPC climbers and hunters lower populations. Unhunted populations grow toward a cap.
- **Writes into the economy.** Large predator populations raise route danger, slow traffic and hurt prosperity, just like bandits and dungeon overflow. Monster materials feed the economy.
- **Contracts.** Culls, hunts and escorts through dangerous country come from these numbers (see Contracts, storylets and authored content).

### Named beasts

- A creature that survives long enough and kills enough travelers, hunters or climbers can become a **named beast**: a unique, persistent threat with its own name, a reputation that spreads through the information system, and a bounty.
- Named beasts grow out of the simulation's own events, not specifically from beating the player.
- **Legal note:** keep named beasts distinct from Shadow of Mordor's patented Nemesis mechanics, which center on enemies promoted for defeating or surviving the player. Promotion here comes from the world's events in general.

## Town life, schedules and weather

Towns run on schedules (decided), and weather is a simulated value that changes schedules, travel, monsters and the senses.

### Schedules

- **Named NPCs keep real schedules:** the blacksmith opens at dawn, the tavern fills at night, guild members drill, sleep and head out. Off-screen they follow coarse versions of the same schedules (see Living world simulation architecture).
- **Unnamed townsfolk** are spawned from population, but where and how many follows time of day: markets busy in the morning, taverns at night, streets empty in a storm (proposed).
- Schedules matter to gameplay: a shop closed at night, a target alone on the walk home, a guild hall empty during a push.

### Weather (proposed)

Weather is a simulated value per region per day, drawn from the current season of the Cycle. Floors under artificial skies have their own weather; enclosed vault floors may have little or none, per `docs/WORLD_BIBLE.md`.

| Weather affects | Example |
| --- | --- |
| Schedules | Shops close and streets empty in storms |
| Travel and trade | Snow and mud slow caravans and cut route traffic |
| Monsters | Some species hunt in fog or at night; migration follows the seasons |
| Sensory stats | Rain masks sound (Hearing), fog limits Sight, darkness rewards darkvision |
| Crime | Storms and night mean fewer witnesses |

### Weather danger

- Weather is atmosphere plus the modifiers above. **No survival mechanics** such as freezing, exposure or required cold gear (decided).
- **Exception for signature floors:** a floor can have a set-piece weather hazard, such as roving blizzards on an ice floor, as a feature of that floor rather than a general survival system.

## Dungeons, discovery and the map artifact

Neither the map nor its dungeons are visible at the start. The player reveals them by exploring, aided by a map artifact that grows stronger as the player does. Dungeons are the main way to advance, and cleared dungeons can become resource sites that build the economy.

### The map artifact

- A parent gives the player the map artifact for their 18th birthday, before Awakening.
- Its power scales with the player's overall level (decided). Before Awakening the player has no mana, so it only records what they have seen.

| Stage | When | What the map shows |
| --- | --- | --- |
| 1. Record | Before Awakening (no mana) | Only places the player has personally seen |
| 2. Sense | From Awakening | Undiscovered locations nearby, even out of line of sight (like Skyrim's compass hinting at an undiscovered location) |
| 3. Heatmap | Higher level and power | A heatmap of where points of interest are, as soon as the player enters the same quadrant of a floor |
| 4. Full | Maxed out | The whole map, locations, resources and more |

**Design role:** the map is the in-world reason the player outpaces a world that otherwise takes decades to clear. NPC guilds explore blind; the player's map sees through terrain.

**Iceberg potential:** at its highest stages, the map's readouts can be one of the subtle "cracks" hinting that the world is a simulation, without ever using sci-fi language.

### Discovery

- Dungeons and points of interest start undiscovered.
- The player can find them by exploration and through the map.
- NPC guilds also discover dungeons over time (rate tuned in the simulation). Their discoveries spread as news through the information system.

### Dungeon types (from the world bible)

- **Outer-floor dungeons:** high-volume procedural interiors behind physical entrance facades (crypt stairs, ruins, caves, sunken bulkheads).
- **Crystal Thresholds:** reserved for special anomalous dungeons and earned dungeon-end links to distant dungeons on the same floor.
- **Spire Doors:** each floor's curated signature content, opened by floor-specific mysteries.

### Spire Doors and NPC progress

- NPC guilds can solve a floor's door mystery and open the path upward.
- **The curated content behind a door is always the player's.** The tower reacts to the artifact the player carries: when the player enters, the door seals behind them and they must clear what is inside, even if an NPC guild opened the path first.

### Dungeon hearts

Every outer-floor dungeon has a heart. Whoever reaches it decides the dungeon's fate, and that choice drives the economy.

| Choice | Result | Who wants it |
| --- | --- | --- |
| Destroy the heart | The dungeon dies permanently. It becomes safe and claimable as a resource site (mine, quarry and so on), and a town can grow around it. | Merchant guild, settlers |
| Leave the heart alive | The dungeon slowly repopulates and re-rolls its procedural layout. It becomes a renewable source of monsters, loot and monster cores. | Climber guilds |

- **Living dungeons are the source of monster cores**, so the number of living dungeons on a floor sets how fast cores enter the economy. Too many living dungeons means core inflation; too few means scarcity.
- **The choice creates conflict without villains.** A merchant guild wanting a mine and a climber guild wanting a core farm are both reasonable. The player, or whoever reaches the heart first, settles it.
- **Repopulation re-rolls the layout**, so a returning run is not the same dungeon twice.
- Spire Door content is curated and one-time; it has no heart choice.

### Overflow

Living dungeons overflow onto the surface, in limited numbers, so the wilds stay dangerous without flooding the world.

- Each living dungeon builds **pressure** over time. Farming it (clearing its monsters) lowers pressure.
- When pressure passes a threshold, the dungeon **overflows**: monsters spill out and settle near the entrance or roam nearby.
- An overflow **grows over time up to a cap** if nobody deals with it.
- **Only a limited number of dungeons can be overflowing on a floor at once** (tunable).
- Active overflows raise route danger and hurt nearby prosperity, so neglect has visible costs and farming is a public service as well as income.
- Clearing overflows is natural work for guild contracts and settlement bounties.
- Dead dungeons (heart destroyed) never overflow.

### Shared dungeons

Dungeons have open-world entry: anyone can be inside a dungeon at the same time as the player. NPC parties are simulated cheaply until the player is near them.

**The dungeon as a graph.** Each procedural interior is generated as a graph of rooms and connections before it is built. An NPC party inside is just a record: current room, strength and wounds, loot carried, goal (reach the heart, farm, hunt someone).

- **Off-screen inside the dungeon:** the party advances room by room on a timer. Fights with monsters resolve by weighted dice against room difficulty. Parties can retreat, get wounded or die.
- **When the player gets close:** the party is spawned at its current room with its current state, and full AI takes over.
- **Traces:** rooms a party has passed through spawn evidence: dead monsters, opened chests, blood, a cold campfire. The player can tell someone is ahead without the party being simulated in full.
- **Dead parties** leave corpses and gear where they fell.

**Encounters.** Meeting a party inside a dungeon uses a small set of encounter templates rather than bespoke dialogue:

| Template | Example |
| --- | --- |
| Parley | Share the route, split the loot, agree who takes the heart |
| Race | Both parties push for the heart |
| Plea | A wounded party asks for help or escort out |
| Demand | A stronger party tells the player to leave or pay |
| Ambush | One side attacks |

- The named NPCs' temperament, guild relations and personal memory of the player choose which template they open with and how they respond.
- Dialogue is built from templates plus those memories, so encounters stay specific without hand-writing each one.

**Crime synergy.** Dungeons have few witnesses, and bodies can plausibly be blamed on monsters. They are the natural place for class hunting, which makes every encounter with a lone climber tense.

### Rewards

Dungeons can reward any of: gear, materials, monster cores, and the claim on the dungeon itself. The best rewards sit behind the boss or in hidden rooms.

| Where | What |
| --- | --- |
| Throughout the dungeon | Materials, monster cores, common gear, consumables |
| Boss room (guards the heart) | The best gear, plus the heart decision and the claim |
| Hidden rooms | Top-tier gear, rare materials, secrets |

- **Hidden rooms give the sensory stats exploration value.** High Sight, Hearing or Perception could reveal hidden doors, hollow walls or air currents, and the map artifact's higher stages could hint at them.
- **NPC parties can loot before you.** Rooms already looted show traces, so arriving first matters.

## Spire Door mysteries and floor structure

Most Spire Door mysteries are built from a set of reusable mystery types with floor-specific theming. Every 10th floor is fully hand-authored, is among the strongest floors in the game, and introduces a new major floor or biome type.

### Mystery types (proposed starting set)

| Type | Shape |
| --- | --- |
| Scattered keys | Find several key fragments hidden across the floor |
| Clue trail | Follow clues through a chain of dungeons and landmarks |
| Conditional guardian | A guardian appears only under certain conditions (time, weather, season, an item) |
| Restoration | Repair or reactivate something broken on the floor |
| Rival knowledge | A rival climber or guild holds the secret; earn, buy or take it |

Each procedural floor picks a type and dresses it in that floor's biome, landmarks and lore.

### Hand-authored floors

- **Every 10th floor** (10, 20, 30 ... 100) is fully hand-authored (decided).
- These are expected to be the strongest floors in the game and get the most polish.
- Each one is the **introductory stage for a new major floor or biome type** (decided).
- Floors 1 and 2 are also authored, as the opening (see `docs/WORLD_BIBLE.md`).

### Biome bands

The tower is organized in bands of ten floors (decided). Each hand-authored 10th floor introduces a major biome type, and the procedural floors after it are variations on that type.

| Band | Floors | Led by |
| --- | --- | --- |
| Opening | 1–9 | Floor 1 (sunlit overgrown frontier, per `docs/WORLD_BIBLE.md`) |
| Band 1 | 10–19 | Floor 10 |
| Band 2 | 20–29 | Floor 20 |
| ... | ... | ... |
| Band 9 | 90–99 | Floor 90 |
| Finale | 100 | Floor 100, the Sovereign Wish |

- Each band reuses one asset kit and one set of enemy families, which keeps production manageable.
- Each band reads as its own era of the climb.
- Proposed: the band's biome sets which mystery types and dressing its procedural floors draw from.

## Party size and floor bosses

Dungeon parties are capped at three, for players and NPCs alike. Floor bosses are the exception: they vary heavily in size, are massively difficult, and are where guilds are most often wiped out.

### Party size

- **Maximum party of 3** in dungeons and normal expeditions, for both the player and NPC parties (decided). This keeps team AI manageable and fights readable.
- **Floor boss raids** can be larger, sized to the boss.

### Floor bosses

- Floor bosses vary heavily in size and are massively difficult (decided).
- Soloing one requires the player to be overwhelmingly overpowered (decided).
- **Floor bosses are the main way guilds get wiped out** (decided).

### The guild leader's call

- The simulation knows a raid's odds from the guild's strength against the boss.
- **The guild leader decides whether to attempt it.** Temperament drives the call: a reckless or desperate leader attacks at bad odds, a cautious one waits and builds strength.
- A failed raid can end in a retreat with losses or a full wipe, depending on the leader calling retreat in time (proposed).
- The player can influence this: advise, join the raid, sabotage it, or take the boss first (proposed).
- Wiped guilds lose named climbers permanently, which reshapes guild politics on the floor.

### Making first-person boss fights hit harder (proposed)

| Problem in first person | Approach |
| --- | --- |
| A huge boss doesn't fit on screen | Design arenas for sightlines and elevation; telegraph attacks with shadows, ground cracks, dust and sound, not only animation |
| Bosses feel like HP sponges | Weak points and breakable parts: overheads crack armor, thrusts hit exposed spots; broken parts change the boss's moveset and drop unique materials |
| Phases are just HP thresholds | Phases change the arena: floors collapse, rooms flood, light goes out |
| Off-screen attacks feel unfair | Sensory stats shine: Hearing tracks the boss in darkness or behind you; Perception's danger sense warns of unseen strikes |
| Allies are decoration | In a raid, NPC allies hold aggro, get thrown, call out, and die for real |
| Hits lack weight | Strong hitstop, camera shake and FOV pulses on big impacts; heavy, slow, readable animation; sound design does much of the work |
| All-or-nothing | Retreat is a real option; the leader or the player can call it |

- The player can retry after dying (respawn); an NPC guild cannot. Same boss, very different stakes.

### Boss size classes (proposed)

First-person melee games rarely have truly huge bosses, because melee needs reach and a huge body does not fit on screen. Bosses are split into four size classes by how hard they are to make fun.

**Size cap (decided):** bosses top out around Skyrim-dragon size. The one exception is bosses that are huge along their length rather than their height.

| Class | Size | Reference | Difficulty to build | Use |
| --- | --- | --- | --- | --- |
| Champion | Human-sized | Vermintide's teleporting Grey Seer fight | Lowest; reuses humanoid AI | Many floors; mobile, tricky duels |
| Giant | 2–4x human | Vermintide's ogres and trolls; Skyrim giants | Proven in first-person melee | Most floor bosses |
| Great | Up to Skyrim-dragon size | Skyrim dragons | Moderate | Signature floors |
| Long | Very long but low: centipedes, serpents, wyrms | — | Moderate | The way to get "huge" in first person |

**Why long bosses suit first person:**

- The head and body stay at sword height, so the player can always reach something.
- The body itself becomes terrain: it walls off parts of the arena, coils to trap the player, and sweeps across the floor.
- Each segment can be a breakable part with its own weak point, which fits the part-breaking design above.
- The scale reads instantly in first person, because the body keeps going past the edge of the screen.

**Prototype first:** build one giant-class boss in the Combat Gauntlet before committing to great or long bosses.

## Build order

Build the simulation foundations first, because almost every other system reads from or writes to them. Stage 1 (the playable combat and dungeon loop) is complete; the current Stage 2 vertical slice work (hero and armor, monsters, magic, Floor 1 assembly per `docs/ROADMAP.md`) runs alongside the foundations. Status: proposed.

**Build layers (each builds on the one above):**

| Layer | Systems |
| --- | --- |
| Now: Stage 2 vertical slice | Combat loop (Stage 1 done), hero and armor (Phase 2C), monsters, magic, Floor 1 |
| 1. Foundations | Simulation core + clock, named NPC data model, information system, dungeon room graph |
| 2. Core systems | Factions and reputation, guild simulation, economy, shared climber AI, hearts and overflow |
| 3. Systems on top | Crime and punishment, contracts, wilderness ecology, schedules and weather, map and discovery |
| 4. Last layer | Storylets and Alter Ego, home and family, player-led guilds, floor bosses and raids, Spire Door mysteries |

Each layer depends on the ones above it: crime needs the information system and factions; contracts need the economy, guilds and dungeons; storylets need events from everything below.

### Why these are the foundations

| Foundation | Why everything needs it |
| --- | --- |
| Simulation core + clock | The calendar, levels of detail and the headless test harness; every system advances on its tick |
| Named NPC data model | Rivals, guild members, merchants, anchor characters and family all share one record format |
| Information system | Crime, prices, rumors, guild news and discovery all travel through it |
| Dungeon room graph | Shared dungeons, NPC parties, hearts, traces and AI pathfinding all read the graph |

### Systems that need deep design before building

These carry the most weight and deserve their own detailed design passes, not just the summaries in this document:

- **Economy:** goods, production rates, buyer demand curves, currency supply and the core exchange rate. A great economy is worth the effort even though it is not the game's main appeal.
- **Information system:** fact format, spread rates, decay and how NPCs act on what they know.
- **Guild simulation:** strength, morale, recruitment, push decisions and collapse.
- **Shared climber AI:** tactics scoring, the squad coordinator and pathfinding in generated dungeons.
- **Dungeon generation:** the room graph, hearts, repopulation and overflow.

### Rules for building

- Prototype each foundation in isolation and prove it in the headless harness before adding systems on top.
- Every new system declares what it reads and writes in the simulation, so dependencies stay visible.
- Keep the vertical slice moving in parallel: the foundations are invisible until there is a fun slice to put them in.

## Open questions and decision log

### Open questions

- [ ] Overflow tuning: pressure rate, per-floor limit on active overflows, overflow cap.
- [ ] Encounter template list and how many concurrent NPC parties a dungeon allows.
- [ ] Confirm the two-tier currency: Floor 1 coin plus monster cores.
- [ ] Confirm the proposed calendar: a 180-day Cycle (4 seasons of 45 days) at about 1–1.25 real hours per in-game day.
- [ ] Punishment tiers: confirm penal conscription, jail and exile.
- [ ] Can the Rogue Climber player register with the city later, and what does registering change? To be worked out alongside the overall story.
- [ ] Guild dues: loot cut or something else?
- [ ] Who controls Spire transit between floors, and is it tolled?
- [ ] How deep cooking goes and what food does.
- [ ] Update `docs/WORLD_BIBLE.md` and `docs/DESIGN_BIBLE.md`: the church never knew the First Ascendant multi-classed (remove "scrubbed from scripture"), and remove the home/camp builder from the world bible.
- [x] Third-person camera: Decided in `docs/SCOPE_DECISIONS.md` (combat is first-person only; exploration-only third-person camera comes later).

### Decision log (2026-12-05 session)

| Area | Decision |
| --- | --- |
| Rivals | Called the Rival system. Persistent named climbers, neutral until in-game actions make them otherwise. Strong guilds hold more named slots. |
| Classes | Only the player multiclasses (holds two). Acquisition follows the 3 routes in `docs/SCOPE_DECISIONS.md` (kill, master grant, rare dungeons). |
| Church | Sincere, not a villain faction. Never knew the saint multi-classed. Class absorption is seen as stealing from the Spark cycle. |
| Respawn | A game convention; the world does not react to it. |
| Factions | Every faction, not just the church, gains and loses influence per settlement. |
| Guilds | Neutral to each other by default. Tier set by frontier floor. Housing ranges from slum barracks to multi-floor halls. Members can be summoned to the front. |
| Succession | Most guilds reject open murder for the seat; only murderous guilds accept it. Covert killings are possible. |
| Player guilds | Same simulation as NPC guilds, plus promote, demote and dungeon assignments. |
| Reputation | Faction numbers plus personal memories for named NPCs; spillover to allies and rivals. |
| Crime | Fully villainous play allowed; criminals lose normal services and use black markets. Planned murder and cleanup must be possible. Assault, theft and murder are core crimes. No smuggling. |
| World advance | The world advances without the player; clearing the tower alone takes decades or centuries. Rates are tuned by simulation. |
| Spire Doors | The player's artifact seals the door behind them, so curated content is always theirs to clear. |
| Pacing | About 200 hours from Floor 1 to 100 with perfect knowledge. 3–5 Awakening cohorts per typical playthrough. Starting village to Spire City is 12 in-game hours. |
| Economy | Simulated in the background, spawning visible caravans and commerce. Building quality, bandits and goods are all connected. |
| Prices | Buyers have individual demand; selling in bulk works only across many buyers. Merchant couriers carry price news. |
| Wealth | The player may become very wealthy; currency is limited or backed so wealth has real effects. |
| Building magic | Expensive one-use items let towns improve over weeks or months. |
| Named merchants | A few key service NPCs per town, all in the merchant guild. |
| Crafting | No full crafting; commissions with named craftspeople; bandages and cooking only; no potion crafting. |
| Map | Given by a parent at 18; grows from recording to sensing to heatmap to full map with power. Map and dungeons start hidden. |
| Dungeons | Every dungeon has a heart: destroy it for a permanent resource site, or leave it alive as a repopulating core source. Living dungeons overflow in limited numbers, growing to a cap. |
| Shared dungeons | Open-world entry; anyone can be inside a dungeon at the same time as the player. |
| Dungeon rewards | Gear, materials, cores and claims. Best rewards come after the boss or from hidden rooms. |
| Sensory stats and map | Sight, Hearing and Perception reveal hidden dungeon rooms. The map artifact scales with overall level. |
| Quests and content | Side content comes from simulation contracts. Authored work: Alter Ego arc, Spire Door mysteries, and storylets for strong named guild leaders and childhood friends. No per-guild storylines, since guilds are generated. LLM at development time only. |
| Childhood friends | Two or three awaken in the player's cohort as climbers; a couple stay ordinary villagers back home. |
| Alter Ego commentary | Talks often, reacting to events; bond level sets how much and how he talks. |
| Housing | Living on Floor 1 is an option, not a requirement. Players buy houses; no home builder. |
| Wilderness ecology | Living monster populations outside dungeons: seasonal migration, growth when unhunted, and named beasts with bounties. |
| Town life and weather | Townsfolk keep schedules. Weather added as a simulated system. |
| Weather danger | Atmosphere and modifiers only, no survival mechanics. Floor-specific hazards like roving blizzards on an ice floor are allowed. |
| Spire Door mysteries | Reusable mystery types with floor theming. Every 10th floor is fully hand-authored, among the strongest floors, and introduces a new major floor or biome type. |
| Biome bands | Floors come in bands of ten; procedural floors build on the biome their authored 10th floor introduces. |
| Class-training guilds | Arena, mages' and thieves' guilds let early players develop their class without climbing. |
| Home and family | The village stays mostly the same, changing slowly. Enemies can deliberately reach the family. |
| Climber AI | Light temperament- and reputation-based behaviors. Every class needs AI able to fight the player, hunt and clear dungeons. |
| Party size and floor bosses | Parties capped at 3 for players and NPCs. Floor bosses vary heavily in size, are massively difficult, need an overpowered player to solo, and are the main cause of guild wipes. The simulation knows the odds; the guild leader decides whether to attempt. |
| Boss size | Capped around Skyrim-dragon size; truly huge bosses are long rather than tall, such as giant centipedes. |
| Goods model | Goods tracked as category × tier; 10 tiers, one per biome band. Staples are untiered. |
| Materials per tier | One new material per category per tier, e.g. a volcanic band's ashen wood, volcanic steel and rubies. |
| Production | Food is tiered (staples vs. ingredients). Raw materials need extraction camps; guilds can run their own camp-to-gear supply chains if they have the personnel. |
