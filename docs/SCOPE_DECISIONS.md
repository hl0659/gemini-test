# Ashen Spire — Scope Decisions & Early Gates

Dec 6, 2026 · Hayden Logan · Live copy: https://claude.ai/artifact/HaomTpPMFdRKAs4Qe5BoXi

Milestone A is cut down to one one-handed sword, first-person only, so the early gates test melee feel and nothing else. This doc records the scope calls from the 6 Dec research session. It sits beside GAME_SYSTEMS_DESIGN.md and doesn't replace it. Where this doc and older docs (DESIGN_BIBLE.md, WORLD_BIBLE.md, ROADMAP.md) disagree, this doc is newer.

## Milestone A scope

The test kit is an arming sword with a free off-hand, played in first person. Everything else waits until sword combat feels good.

| Item | Call | Why |
| --- | --- | --- |
| Test weapon | Arming sword (one-handed) | A 118 cm longsword held one-handed only makes sense with something in the off-hand. The arming sword is the historical one-handed knightly sword. |
| Shield | Deferred; core to the Knight specialization, not the base warrior, so it returns with the Knight | It doubles the grip work and caused most of the first-person framing and clipping problems (view blocking, forearm strap vs. gauntlet cuff, fingers through the boss). |
| Longsword | Deferred, returns later as a true two-hander | Two hands on one handle means two grips plus off-hand IK held through every swing. |
| 2 basic spells | Out of Milestone A | Spells come from multiclassing, which is a later feature. |
| Free off-hand | Loose fist near the chest in guard, out of frame during swings | It can't hang at the side in first person. |
| Third-person camera | Not in Milestone A | Exploration-only third person is still the plan, built later. |

### Base warrior kit

The base warrior's Q and E skills work with any one-handed melee weapon, because specializations narrow weapon choice later and the base kit has to carry players for a long time. Milestone A builds these two:

- **Kick:** a posture-breaking boot to the chest. It works with anything in hand and needs only one leg animation.
- **Battle surge:** clean hits, blocks and parries build a meter; spending it gives a few seconds of faster attacks and no flinching. It rewards playing the core melee well, whatever the weapon.

## Animation strategy

The game uses three animation sets, the way Vermintide 2 does. Only the first-person set has to be excellent. Mocap goes where natural full-body motion is what's wanted.

| Set | Seen by | Quality bar | Source | When |
| --- | --- | --- | --- | --- |
| First-person combat | The player | VT2-level clarity; drives hit detection | Authored for the camera on an arms rig in camera space | Milestone A |
| Enemy knights | The player, up close, reading tells | Good: weighty, readable windups | Mocap (self-recorded, wooden sword or broomstick for weight) | After first-person combat feels good |
| Player third-person | Co-op teammates, exploration camera | Readable: shows what the player is doing | Reuses the enemy knight mocap | When co-op or the exploration camera needs it |

- One shared full-body set can't reach VT2-level first-person clarity. Swings staged for the eyes look cramped from outside, and natural swings drop below the camera, which is what happened with the hip-level Mixamo clips.
- Readable tells come mostly from timing (windup length, a hold before release, silhouette), which can be tuned in-engine without re-animating.
- Mocap candidates: Epic's MetaHuman Animator Markerless Motion Capture plugin (free, commercial use OK, solves straight onto the MetaHuman skeleton, but experimental) and toyxyz RGB MoCap (runs locally on a 16 GB card with ExMR; SMPL-X license is non-commercial, so a commercial release would need a Meshcapade license). Run the same clip through both and compare.

## The grip fix

The sword grip gets posed by eye around the real sword mesh, replacing the angle table in code. It's the first task back on the desktop.

**What's wrong now** (symptom: limp hand, fingers through the handle):

- Finger curls come from a hard-coded table (`GetFingerCurlProfile`), applied as one-axis bends. The index finger gets 112° of total bend and the pinky 130°; a real hand on a 3.2 cm grip bends roughly 180–220°.
- The metacarpals are locked flat, so the palm can't cup and the pinky can't wrap the diagonal handle (`min_grip_mm = -16.9 mm` on `pinky_02_r`).
- The pose and `weapon_r_socket` were tuned separately in numbers, so every fix to one broke the other.

**Plan:**

1. Export the MetaHuman body with the player's gauntlets from UE as FBX.
2. In Blender, set the handle diagonally across the palm (index-finger base to the heel of the hand), close the fingers with GripKit, then cup the palm by bending the ring and pinky metacarpals slightly. Judge against a reference photo of a real grip on a broom handle.
3. Export one frame as an animation and import it onto `SK_Ashen_MetaHuman`.
4. Layer that pose onto the finger bones instead of the curl table.
5. With the sword as a preview mesh in the skeleton editor, place `weapon_r_socket` by eye in the posed hand.
6. Delete the curl table.

Fallback: if the FBX round trip mangles the bones, pose the fingers in UE with the MetaHuman Control Rig in Sequencer and bake it to an animation.

Finger motion like idle flexing or regrips comes later, either keyed into individual clips or as a blend between a relaxed-hold pose and a squeeze pose.

## Classes and weapons

There are three base classes (warrior, mage, rogue) with class specializations. Multiclassing is what sets the player apart from ordinary climbers.

- **Classes gate weapons, VT2-style.** Each class has access to a set of weapons. The animation budget is set by the number of weapon move sets, not the number of classes.
- **Fixed weapon kits.** A main hand plus off-hand pairing is one item with its own move set (for example, sword and shield). There's no Skyrim-style free mixing.
- **Warrior:** melee weapons, no daggers. Benefits most from the Milestone A combat work.
- **Rogue:** stealth, bow and arrows, mobility.
- **Mage:** open-handed essence channeling with no specializations; see Magic.
- **No base-class slump.** Each base class needs engaging core mechanics and combat from hour one; specializations add to that kit rather than unlocking the fun.
- **Multiclassing** is the source of the sword-plus-spells idea. It's a later feature, not part of the early gates.

## Rogue, stealth and bows

The rogue comes second, after the warrior. Its slippery feel is mostly movement code and camera (dodge timing, momentum, slides), not animation.

- **Stealth:** start from a Skyrim-style detection system and fix its worst habit, guards forgetting instantly. Guards hold their alert state after something like a death in front of them. Later this connects to the living-world information system, so a guard who saw a body can warn others and a town stays on edge.
- **Bows:** there are few animations (draw, hold, release, nock, a few variants), but every one is a hand-contact problem: the string hand pinches string and arrow, the bow hand wraps a grip, and the arrow rests between them. Build bows after the sword grip process is proven, since they reuse it.
- **Bow feel** comes mostly from draw weight read through the camera and sound, a slight shake on a long hold, and arrow flight.

## Specializations

A class specialization (for example Knight or Duelist for the warrior) is an addition to the soul. That one idea explains every way to get one.

- **Three routes:** kill someone who holds the specialization, be granted the piece by a master, or find it in rare dungeons.
- **Why masters exist this early:** a master isn't necessarily a stronger climber, just someone who carries a piece. The first pieces came out of the Spire's dungeons and spread from there through grants and killings. All warrior and rogue masters live in the main city on Floor 1 and appear as the simulation runs: when an NPC climber carrying an unclaimed specialization would die, they retire to Floor 1 instead and become its master. The player hears about it through the information system and can learn the specialization by meeting the master's requirements (reputation with them, class level, dungeons cleared or similar). Masters teach anyone who qualifies, so a grant is a copy, not succession.
- **Not permanent:** classes and specializations swap for free at any safe area (camp, home). No one is locked into one specialization; a thousand-hour game on one world needs that freedom.
- **The shield is core to the Knight**, not to the base warrior.
- **Mages don't specialize;** they grow through essences.
- **Training on dummies is allowed.** The "no dummy-grinding" line in DESIGN_BIBLE.md is wrong and should be removed.

### Census and retirement

1. **Census:** the simulation tallies classes and specializations among NPC climbers and steers new climbers toward scarce ones. The Spire keeps advancing without the player, and every specialization eventually has carriers.
2. **Retirement check:** for each specialization, the simulation asks whether every player character currently in the world has it. If yes, no master is needed. If no, the next carrier who would die retires to Floor 1 instead and becomes its master.
3. **Pieces belong to characters, not the world.** Whoever kills a master, host or guest, takes the piece. The master is gone from that world, the check reopens, and the next dying carrier retires.
4. **No cover story needed.** Retirement happens once per specialization, rare enough to pass as luck. A short injury line in the master's dialogue is optional.

## Co-op

Co-op is planned, scoped to avoid a jump in scale.

- Up to 3 players in the host's world, on expeditions and dungeons. There's no shared persistent world.
- Gameplay code is written network-ready now: server-authoritative, no "player 0" assumptions.
- Co-op is implemented and tested after the vertical slice.

## Magic

Mages cast open-handed, channeling one of six essences. Shapes decide the gesture and the spell, and fusion is built into the slot system. Mages grow by discovering and practicing essences, not through specializations.

### Slots and inputs

- **Class slots for everyone:** Q and E belong to the main class, R to the second class, and F fuses the two.
- **Same class twice:** Knight + Knight picks 4 knight skills. Mage + Mage channels essences on Q/E/R, and F fuses the last two essences channeled.
- **Same essence twice is allowed.** Fusing an essence with itself is an overchannel: an amplified version of the current shape. Specialists are a valid build.
- **Martial + mage:** R channels one essence and F is the class's fusion verb with that essence as its flavor (Knight + Mage = an aura in the essence on R).
- **Inputs while channeling:** LMB tap and LMB hold cast the player's crafted spells for that essence. RMB is a fixed ward. RMB + LMB is a fixed nova, an expensive panic button.
- **Switching essences costs time.** The old essence's light fades from the hand and the new one ignites, which also telegraphs the swap to enemies.

### Essences

| Essence | Role | Status | Acquired through |
| --- | --- | --- | --- |
| Fire | Damage over time, area denial | Burn | Teachers and guilds |
| Frost | Control | Slow, freeze, shatter | Teachers and guilds |
| Lightning | Burst, chains | Stun | Teachers and guilds |
| Force (Force and Space merged) | Moves bodies: push, pull, blink, levitate, self or others | Stagger, posture damage | Rare: deep exploration, discovery, elite trade |
| Life | Healing, regeneration, mage light; sun-like look | Blessed | The church, or self-taught (the mages' guild doesn't teach it) |
| Death | Drain, curses, necromancy | Wither (cuts healing and posture recovery) | Rare: deep exploration, discovery, elite trade |

- **Fusions:** 15 cross-essence pairs plus 6 overchannels. Fusions should come from rules that combine essence properties with the current shape, not 21 hand-authored spells.
- **Elemental floors** give their monsters resistance to their essence, so specialists are strong on some floors and weak on others.
- **Necromancy:** raise only what you've killed (the minion reuses that enemy's model, animations and AI). The raised-minion cap scales with Death rank, and the spell is gated behind high Death rank or extreme rarity. Minions don't count toward the party cap of 3. Necromancy isn't a crime.
- **The church and Life:** the church hoards Life magic. Most healers in the world are church healers on loan, which is a major source of church income. A rented healer takes one of a party's 3 slots. Any high-tier guild that wants to survive needs powerful independent healers or has to bend the knee to the church, which gives the church real political leverage. Independent Life mages, including a self-taught player, are scarce and sought after.
- **Animation cost:** one base hand pose per essence (with light VFX, BioShock-style) plus one gesture per shape. Essence poses run on the same hand-pose layer as the sword grip.
- **Out-of-combat effects** are out of scope, except Force movement.
