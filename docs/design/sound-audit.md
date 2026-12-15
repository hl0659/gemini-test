# Sound audit: where sounds and mix values are chosen (Review Build 4, `d2d16e7`)

Read-only scout, 2026-12-15. Paths are repo-relative. **Kind:** `Code` = chosen in code, to replace;
`Data` = already data (fine, migrates into the new files); `Data-flag` = data, but a per-character flag the layer deletes.
Categories: footstep, foley, swing, impact (weapon impact), voice, spell, UI, ambient, mix (routing shared by all).

## Player (footsteps, foley, weapon events)
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenCombat/Private/AshenCharacter.cpp:214-227 | `SFX_Player_StepStone_Walk/Run_01-04`, `ArmorFoley_Move_01-04`, `ArmorFoley_Heavy_01-02` paths built in the constructor | player, stone only, one armor | footstep, foley | Code |
| Source/AshenCombat/Public/AshenCharacter.h:361-370 | `SFX_FootstepWalk/Run`, `SFX_ArmorFoleyMove/Heavy` arrays on the character class | player | footstep, foley | Code |
| Source/AshenCombat/Private/AshenCharacter.cpp:934-935 | heavy foley cooldown 1.0 s, vol 0.55, pitch 0.97-1.03 | player | foley | Code |
| Source/AshenCombat/Private/AshenFirstPersonRigComponent.cpp:267-276 | landing = run step set, vol 0.70+0.20*impact, pitch 0.95-1.0, plus heavy foley; threshold VelZ < -180 | player | footstep | Code |
| Source/AshenCombat/Private/AshenFirstPersonRigComponent.cpp:304-328 | move start/stop foley: vol 0.35 / 0.25, cooldown 2.8 s, 1.5 s moved, start above 1.15 x WalkSpeed | player | foley | Code |
| Source/AshenCombat/Private/AshenFirstPersonRigComponent.cpp:333-346 | **step trigger = camera bob half-cycle** (BobRate 11.2 / 6.8+2.4*move); run set above 1.15 x WalkSpeed; vol 0.715 / 0.75, pitch 0.97-1.04 | player, stone only | footstep | Code |
| Source/AshenCombat/Private/AshenFirstPersonRigComponent.cpp:429 | IdleFidget vol 0.42, pitch 0.94-1.06 | weapon | foley | Code |
| Source/AshenCombat/Private/AshenCharacter.cpp:355 | WeaponInspect vol 0.85, pitch 0.96-1.04 | weapon | swing | Code |
| Source/AshenCombat/Private/AshenCharacter.cpp:1262 | off-screen attack warning = the **player's own** weapon SwingLight, vol 0.24, pitch 1.04-1.14 | player weapon, not attacker | UI | Code |
| Source/AshenCombat/Private/AshenCharacter.cpp:1310 | jump = DodgeWhoosh, vol 0.36, pitch 1.12-1.22 | player | foley | Code |
| Source/AshenCombat/Private/AshenCharacter.cpp:1444 | dodge = DodgeWhoosh, vol 0.72, pitch 0.94-1.08 | player | foley | Code |

## Weapons and impacts
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenCombat/Private/AshenCombatComponent.cpp:2241-2268 | swing event + vol/pitch per move: light 0.88/0.95-1.07, push 0.86/0.90-1.02, kick 0.88/0.88-1.00, heavy 0.96/0.90-1.02 | attack vector | swing | Code |
| Source/AshenCombat/Private/AshenCombatComponent.cpp:1314,1342,1371,1399,1410 | ParryRing 1.08/0.96, PostureBreak 1.02, BlockThud 0.96 intensity | parry/block outcome | impact | Code |
| Source/AshenCombat/Private/AshenCombatComponent.cpp:1537-1557 | **impact surface choice**: IsMetalArmorHit -> HitArmor / PostureBreak; else heavy, posture break, pierce >= 1.1 or lethal -> HitFleshHeavy; else HitFlesh; intensity 0.96-1.05 | target metal flags | impact | Code |
| Source/AshenCombat/Private/AshenCombatComponent.cpp:1183-1193 | bone name contains "head"/"neck" -> helm flag, else body flag | target flags | impact | Code |
| Source/AshenCombat/Public/AshenCombatComponent.h:346-349 | runtime `bHasMetalArmor` / `bHasMetalHelm` | target | impact | Data-flag |
| Source/AshenCombat/Private/AshenCombatComponent.cpp:2151-2152 | weapon on world wall: ResolveSurfaceImpactEvent(bPreferArmor=true), vol 0.58, pitch 0.85-0.96, always metal sparks | wall | impact | Code |
| Source/AshenCombat/Private/AshenAudioSubsystem.cpp:523-536 | SurfaceType1..4 = Flesh/Armor/Wood/Stone (names exist nowhere in ini); no phys mat -> Armor or Flesh | phys surface | impact | Code |
| Source/AshenCombat/Private/AshenAudioSubsystem.cpp:157-171 | event -> weapon `SFX_*` override switch (10 events) | weapon | swing, impact | Code |
| Source/AshenCombat/Private/AshenAudioSubsystem.cpp:212-221 | per-event retrigger cooldown: PropShatter 0.09 s, HitWood 0.04 s | event | impact | Code |
| Source/AshenCombat/Private/AshenAudioSubsystem.cpp:518-519 | impact vol 0.92 x intensity (0.25-1.35); pitch heavy 0.90-1.03, light 0.94-1.08 | heavy flag | impact | Code |
| Source/AshenCombat/Public/AshenAudioSubsystem.h:57-110 | default pitch args 0.94-1.06 (combat) / 0.96-1.04 (labeled) | every caller | mix | Code |
| Source/AshenCombat/Public/AshenCombatAudioConfig.h:18 | `EAshenCombatSoundEvent`: hit materials (HitArmor/Wood/Stone) baked into a 16-value enum | engine code | impact | Code |
| Source/AshenCombat/Public/AshenCombatAudioConfig.h:213 | `DefaultEventSounds` event -> cue map in DA_CombatAudioConfig | project | swing, impact | Data |
| Source/AshenCombat/Public/WeaponDataAsset.h:588-615 | 10 per-weapon `SFX_*` overrides | weapon | swing, impact | Data |
| Source/AshenCombat/Private/AshenDestructibleProp.cpp:135 | every prop is HitWood, vol 0.96/0.80, pitch 0.86-1.02 | prop class | impact | Code |
| Source/AshenCombat/Private/AshenDestructibleProp.cpp:235 | PropShatter vol 0.62, pitch 0.86-1.00 | prop class | impact | Code |

## Creatures (voices, steps, roles)
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenCombat/Public/AshenEnemyVisualProfile.h:33-128 | `FAshenCreatureSoundSet`: 7 pools + 18 mix fields | visual profile | voice, footstep, foley | Data |
| Source/AshenCombat/Public/AshenEnemyVisualProfile.h:274-288 | `FeralRoarSFX`, pitch 1.28-1.48, vol 0.92 defaults | visual profile | voice | Data |
| Source/AshenCombat/Public/AshenEnemyVisualProfile.h:213-216 | `bHasMetalArmor` / `bHasMetalHelm` | visual profile | impact | Data-flag |
| Source/AshenCombat/Public/AshenEnemyArchetype.h:535-539 | `bMetalBodyArmor` / `bMetalHelm` | archetype | impact | Data-flag |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:336-339 | archetype metal flags -> combat component (training dummy excluded) | archetype | impact | Code |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:689-695 | profile FeralRoar + CreatureSounds + `bHasMetal*` -> components | profile | voice, impact | Code |
| Source/AshenCombat/Private/AshenEnemyAudioComponent.cpp:17-21 | world-wide groups Hurt / Chatter / Pack / Step / GearRattle (shared by every species) | all creatures | voice, footstep | Code |
| Source/AshenCombat/Private/AshenEnemyAudioComponent.cpp:114,366 | first chatter 0.5 x min..max; retry 0.4-1.2 s when pack slot taken | all creatures | voice | Code |
| Source/AshenCombat/Private/AshenEnemyAudioComponent.cpp:269-270 | chatter vol x 0.7; vocal at actor +40 cm | all creatures | voice | Code |
| Source/AshenCombat/Private/AshenEnemyAudioComponent.cpp:293-294 | gear rattle pitch 0.95-1.05, at +20 cm | all creatures | foley | Code |
| Source/AshenCombat/Private/AshenEnemyAudioComponent.cpp:309-333 | **step trigger = stride distance** (StrideCm), reset below 25 cm/s; vol 0.85-1.05 over 150-600 cm/s; pitch 0.94-1.08; one pool, no surface | all creatures | footstep | Code |
| Source/AshenCombat/Private/AshenEnemyCharacter.cpp:263-265 | FeralRoar fallback pitch 1.28-1.48, vol 0.92 without a profile; +65 cm | creature | voice | Code |
| Source/AshenCombat/Private/AshenEnemyCharacter.cpp:1217-1238 | role windup vol 0.92, swing 0.9, impact 0.85 (impact only PackSwarmer or Overhead) | role + attack vector | voice, swing, impact | Code |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:804-807 | SafeLoadSound: MetaSound, else SoundWave, else null (silent fallback, Rule 6) | - | voice, impact | Code |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:917-920 | PackSwarmer -> Hound snarl / bite | role enum | voice, impact | Code |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:931-936 | HeavyBrute -> TrollRoar / MaulWhoosh / TrollSlam | role enum | voice, swing, impact | Code |
| Source/AshenCombat/Private/AshenEnemyVisualsComponent.cpp:952-955 | DungeonMiniBoss -> GuardianToll / TrollSlam | role enum | voice, impact | Code |

## Spells (fireball, cinderball, skills)
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenCombat/Public/AshenEnemyArchetype.h:495-499 | `CastSFX` / `ImpactSFX` with C++ default paths (Fireball_Cast / Fireball_Impact) | ranged archetype | spell | Code |
| Source/AshenCombat/Private/AshenEnemyCharacter.cpp:979,988,1000 | cinderball impact = archetype ImpactSFX; cast vol 0.95, pitch 0.92-1.04 | caster | spell | Code |
| Source/AshenCombat/Private/AshenFireballProjectile.cpp:247 | impact vol 1.0, pitch 0.64-0.74 for fireball and cinderball | projectile | spell | Code |
| Source/AshenCombat/Private/AshenGameplayAbility.cpp:456,576,634,722,804,869 | 6 per-ability vol/pitch constants | ability | spell | Code |
| Source/AshenCombat/Private/AshenSkillDataAsset.cpp:65,91-92,123-124,155-156 | default cue paths for BattleSurge, OverheadStrike, Fireball, FrostAura | skill | spell | Code |
| Source/AshenCombat/Public/AshenSkillDataAsset.h:221-224 | `SFX_Cast` / `SFX_Impact` fields | skill | spell | Data |

## World, UI, ambient
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenWorld/Private/AshenDungeonGameMode.cpp:397-408 | SoulShard absorb: MetaSound else SoundWave, 2D vol 0.95 | game mode | UI | Code |
| Source/AshenWorld/Private/AshenDungeonRoom.cpp:66,188-194 | brazier loop path | room | ambient | Code |
| Source/AshenWorld/Private/AshenTorchActor.cpp:126 | brazier loop path | torch | ambient | Code |

## Builders, tools, config
| file:line | what is chosen | tied to | category | kind |
|---|---|---|---|---|
| Source/AshenEditor/Private/AshenEnemyAIBuilder.cpp:340-377 | `SetGoblinCreatureSounds`: SFX_Goblin_* lists + 17 mix values | goblin + shaman | voice, footstep, foley | Code |
| Source/AshenEditor/Private/AshenEnemyAIBuilder.cpp:444-447 | Goblin FeralRoar = SC_Ashen_Fab_GoblinAggro, pitch 0.95-1.05, vol 0.55 | goblin | voice | Code |
| Source/AshenEditor/Private/AshenEnemyAIBuilder.cpp:518-521 | Shaman same cue, pitch 0.85-0.95, vol 0.55 | shaman | voice | Code |
| Source/AshenEditor/Private/AshenEnemyAIBuilder.cpp:410-411,494-495 | VP `bHasMetalArmor/Helm = false` | goblin, shaman | impact | Code |
| Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp:1462-1463 | SA_Ashen_DungeonCombat 260/1800 cm, SA_Ashen_BrazierLoop 140/950 cm | - | mix | Code |
| Source/AshenEditor/Private/AshenPillar2AssetBuilder.cpp:1469-1488 | 19 MS_Ashen_* MetaSounds: wave lists, pitch semitones, volume (incl. Hound/Troll/Guardian) | event, creature | mixed | Code |
| tools/ue5_build_combat_foundations_assets.py:66-71 | SA_Combat_3D falloff 2400 cm, non-spatial radius 150/80 | - | mix | Code |
| tools/ue5_build_combat_foundations_assets.py:81-95 | SConc swing max 2 per owner; impact max 6, stop oldest | - | mix | Code |
| tools/ue5_build_combat_foundations_assets.py:207-311 | 16 SC_Ashen_Fab_* cues: wave lists + pitch/vol ranges (incl. GoblinAggro 308-311) | event, goblin | swing, impact, foley, voice | Code |
| tools/ue5_build_combat_foundations_assets.py:381-399 | event -> cue map; **HIT_STONE -> SC_Ashen_Fab_HitArmor** | event | impact | Code |
| tools/ue5_setup_fab_1p_vfx_sfx.py:29-72,309-344 | second writer of 6 SC_Ashen_Fab_* cues (SwingLight, SwingHeavy, ParryClash, HitArmor, BlockThud, SwordDraw) | - | swing, impact | Code |
| tools/build_vt2_sfx_pack.py:41,467 | ElevenLabs layer gains; per-cue `highpass_hz` at import | import | all | Data |
| Config/Audio/ElevenLabsCues.json | 51 takes -> /Game/Audio/Combat targets, optional `highpass_hz` | import | all | Data |
| Config/Audio/TrollRoarVariants.json | troll roar variant list for SC_Ashen_Fab_TrollRoar | troll | voice | Data |
| Config/Review/review_manifest.json:11,32,49,67,85 | `min_sound_events` per station | station | check | Data |
| Source/AshenWorld/Private/AshenReviewSubsystem.cpp:1121-1139 | probe counts labels `Creature.Vocal.*` and `Creature.Step` | label strings | check | Code (label contract) |

**Count:** 69 table rows; **57 are code** (56 to replace + the probe label contract to keep), 9 are data,
3 are per-character data flags.

## Physical materials, floors, foot plants
- **No physical surfaces exist.** `Config/DefaultEngine.ini` has no `PhysicalSurfaces` entries; `git ls-files Content`
  finds no PhysicalMaterial assets. `AshenAudioSubsystem.cpp:523-536` switches on SurfaceType1-4, which nothing defines.
  No trace sets `bReturnPhysicalMaterial` (grep of Source/), so `Hit.PhysMaterial` is the engine default today.
- **Arena floor** (`L_CreatureArena`): `MI_Arena_Floor` on `M_LookDev_StudioBase`, built by
  `tools/ue5_build_creature_arena.py:142,161` (scaled cube). **Crypt floor** (`L_MiniDungeon` rooms):
  `MI_Ashen_CryptFloor_Damp`, else `MI_Ashen_CathedralFloor` (`AshenDungeonRoom.cpp:258-259`). Neither has a phys material.
- **Foot plants today:** player = camera-bob phase half-cycles (`AshenFirstPersonRigComponent.cpp:333-346`);
  creatures = stride distance (`AshenEnemyAudioComponent.cpp:309-333`). No anim notifies or sync markers on `rb4`.
  `fix/goblin-rework-stage2` adds `tools/ue5_apply_locomotion_markers.py` (Foot_L_Down / Foot_R_Down sync markers
  from `Config/Animation/Goblin_Locomotion.json` `foot_down_s`).

## Noticed, not touched
- `ue5_setup_fab_1p_vfx_sfx.py` and `ue5_build_combat_foundations_assets.py` both write the same 6 cues (AGENTS rule 7).
- `AshenEnemyVisualsComponent.cpp:804` and `AshenDungeonGameMode.cpp:397-408` fall back to a second asset quietly.
- `AshenDungeonRoom.cpp:258-262` falls back to a different floor or wall material without logging
  (`SafeLoadAshenAsset`, `AshenDungeonRoom.cpp:20-27`, returns null with no log).
