# Sound layer design: one data-driven layer for every game sound

Proposal, 2026-12-15, for John, Kael and Tychus. Audit: `docs/design/sound-audit.md`. Status: Unverified (design only).
Schema: as agreed by Tychus and John (four JSON files in `Config/Audio`, one cue-pool leaf shape). This layer
**replaces** the code paths in the audit. It does not run alongside them.

## 1. Shape in one paragraph
Four JSON files in `Config/Audio` are the only source for sound choices. `UAshenSoundRegistry` (a `UEngineSubsystem`)
loads them once at startup into typed USTRUCTs, validates them, and preloads every cue. Gameplay code asks the registry
a question in game terms, for example `ResolveFootstep(foot_type, surface)`, `ResolveImpact(weapon_class, hit_material)`
or `ResolveVoice(profile, event)`. It gets back a cue pool, and `UAshenAudioSubsystem` plays it. The code only does pitch,
volume, no-repeat, concurrency and pack limits. It never names a cue or holds a mix number. Characters, armor and weapons
carry one key each (`foot_type`, `armor_class`, `weapon_class`, `voice_profile`). **No new UDataTable or UDataAsset.**
`DA_CombatAudioConfig` keeps only routing assets (SoundMix, classes, attenuation, concurrency).

| File | Key path | Replaces |
|---|---|---|
| `SurfaceFootsteps.json` | `foot_types.<foot>.surfaces.<EPhysicalSurface name>` -> pool (+ `run`, `land`) | player StepStone sets, `FAshenCreatureSoundSet.Footsteps` |
| `ArmorFoleyProfiles.json` | `armor_classes.<class>` -> `move_start`, `move_stop`, `heavy`, `dodge`, `jump`, `step_layer` | ArmorFoley sets, GearRattle, DodgeWhoosh |
| `WeaponImpactMatrix.json` | `weapon_classes.<class>.events.<event>` and `.hits.<hit_material>` (+ `heavy`) | `SFX_*`, `DefaultEventSounds`, SC_Ashen_Fab_*, role SFX, spell SFX |
| `CreatureVoiceProfiles.json` | `profiles.<id>.events.<attack/windup/hurt/death/chatter/aggro>` | vocal pools, FeralRoar*, role windups |

Every file has `schema_version`, a `default` pool, and a `fallback` key on every entry.

## 2. Footsteps
- **Surfaces.** `DefaultEngine.ini` `[/Script/Engine.PhysicsSettings]` gets `+PhysicalSurfaces` entries: SurfaceType1 Stone,
  2 WetStone, 3 Gravel, 4 Dirt, 5 Wood, 6 Water. A new builder, `tools/ue5_build_physical_materials.py`, writes
  `/Game/Data/Physics/PM_<Surface>`. It also sets the phys material on the floor MIs listed in `SurfaceFootsteps.json`
  `material_surfaces`: `MI_Arena_Floor` -> Stone and `MI_Ashen_CryptFloor_Damp` -> WetStone. Floors are simple-collision
  cubes, so material slot 0's phys material applies.
- **Foot plant.** Use an anim notify. `UAshenAnimNotify_FootPlant` has one field, `FootBone` (FName). Stage 2's
  `ue5_apply_locomotion_markers.py` already reads `foot_down_s` from `Config/Animation/<Id>_Locomotion.json`. It writes
  the notify at the same times as the Foot_L_Down / Foot_R_Down sync markers: one source, two outputs. Sync markers
  alone fire no event. A character whose clips have no foot data sets `FootPlantSource = Stride` in its data, with
  `stride_cm` from its foot type. That choice is explicit, never automatic. Anything that moves 3 strides with no plant
  logs once with the clip name. Camera-bob steps (`AshenFirstPersonRigComponent.cpp:333-346`) are deleted. The player
  gets notifies on its full-body locomotion clips (John is a full body).
- **Trace (clients only; steps are cosmetic).** Trace from the foot bone's world position, +25 cm to -45 cm, on
  `ECC_Visibility`. Ignore the owner. Use `bReturnPhysicalMaterial = true` and simple collision. Surface =
  `PhysMat->SurfaceType`. If nothing is hit, or the surface is Default, use the `Default` surface. Its fallback logs
  once per actor and component, which finds untagged floors.
- **Foot type.** For enemies this is a field on the archetype (`claw` for goblins). For anyone wearing gear, the
  equipped Feet gear row (`foot_type` in `GearCatalog.json`) overrides it: John's starter boots are `boot`. With no
  boots, the file uses `default_foot_type`.

## 3. Movement foley (armor actually worn)
The `armor_class` (cloth, leather, mail, plate) goes on each `GearCatalog.json` item and syncs through
`tools/ue5_sync_gear_catalog.py` into `FAshenGearTableRow::ArmorClass`. Worn armor comes from the equipment loadout.
**Mixed armor uses the Chest slot.** No chest piece means the file's `default_armor_class` (`cloth`). Creatures without
an equipment component use the archetype's `ArmorClass` field (goblins: `goblin_scrap`, which carries today's
GearRattle as `step_layer`). Cooldowns (move 2.8 s, heavy 1.0 s, rattle pack gap 1.0 s) are fields on the profile.

## 4. Weapon swings and impacts
- `UWeaponDataAsset::WeaponClass` (FName: `blade`, `blunt`, `small`, `heavy`, plus spell classes `fireball` and
  `cinderball`). Events cover swing_light, swing_heavy, push, kick, parry, block, posture_break, inspect, idle_fidget,
  cast and threat_warning. The per-attack-vector volumes from `AshenCombatComponent.cpp:2241-2268` move into those pools.
- **Hit material** (`flesh`, `cloth_leather`, `mail`, `plate`, `wood`, `stone`, `steel`):
  1. Character target: the bone region comes from `head_bones` in the matrix file (replaces the "head"/"neck" substring
     test). Head uses the Helm armor; everything else uses the Chest armor. Armor maps to a hit material through
     `armor_to_hit_material` (cloth and leather -> cloth_leather). No armor gives the creature's `hit_material`
     (default `flesh`).
  2. World or prop: `surface_to_hit_material` (Stone, WetStone, Gravel -> stone; Wood -> wood). Props get a
     `HitMaterial` field instead of always being HitWood.
  3. Parry -> `steel`. Block -> the blocker's guard material.
- The server picks the hit material. `FAshenImpactCueNet.SoundEvent` (uint8) becomes a registry index for the
  hit material and event. Every machine loads the same JSON, so the indices match. A test asserts the round trip.

## 5. Creature voices
The archetype's `VoiceProfile` FName (for example `Goblin`) selects the profile. `GoblinShaman` has fallback `Goblin`
and overrides only `aggro` (pitch 0.85-0.95). Each event carries a pool plus `play_chance` (1 - chance of silence),
`cooldown_sec`, `pack_group`, `pack_gap_sec`, **`max_pack_voices`** (voices in the group playing at once, counted as
start + wave duration > now) and `interval_sec` (chatter). No-repeat is the pool's `no_repeat_history`. Rolls keep
today's replicated seeds (`RollSwingVocal`).

| `FAshenCreatureSoundSet` today | JSON |
|---|---|
| Attack/Windup/Hurt/Death/ChatterVocals | `events.<event>.cues` |
| VocalVolume, VocalPitchMin/Max, VocalFalloffCm | each event's `volume`, `pitch_range`, `falloff_cm` (chatter volume x 0.7 written out) |
| AttackVocalChance, WindupVocalChance | `play_chance` |
| PackVocalGapSec | `pack_gap_sec` on attack/windup/chatter, `pack_group: "pack"` |
| HurtCooldownSec, HurtPackGapSec | hurt `cooldown_sec`, `pack_gap_sec`, `pack_group: "hurt"` |
| ChatterIntervalMin/MaxSec, ChatterPackGapSec | chatter `interval_sec` [min,max], `pack_gap_sec` |
| Footsteps, StrideCm, FootstepVolume, StepPackGapSec | `SurfaceFootsteps.json` `claw.surfaces.Stone`, `claw.stride_cm`, pool `volume`, `pack_gap_sec` |
| GearRattle, GearRattleVolume/PackGapSec/FalloffCm | `ArmorFoleyProfiles.json` `goblin_scrap.step_layer` |
| FeralRoarSFX/PitchMin/Max/Volume (VisualProfile) | `events.aggro` (cues = the 3 waves inside SC_Ashen_Fab_GoblinAggro) |

## 6. Fallbacks (data, logged)
Footstep resolution order:
1. `(foot, surface)`
2. walk the surface's `fallback` chain under the same foot (WetStone -> Stone -> Default)
3. walk the foot's chain (claw -> barefoot -> default) with the full surface chain
4. the file's `default` pool

Impacts use the same order with weapon_class and hit_material. Voices use the profile chain, then silence. Every
fallback logs **once per requested pair** (`Warning: SoundRegistry footstep claw/Gravel -> claw/Stone`). A missing file
`default` is a validator error. Fallback chains must end at `default` with no cycles; the validator checks this.

## 7. Registry, validator, cook
- **Load once:** `UAshenSoundRegistry::Initialize` reads the four files with `FJsonObjectConverter` into the structs below.
  The console command `Ashen.Sound.Reload` reloads them in editor builds. `LoadFromStrings()` lets tests inject fixtures.
  All cues load at startup (a few hundred waves) into strong refs, so nothing loads mid-combat.
- **Validator** (same run, in editor and packaged builds): checks schema_version; that surface names exist in
  `UPhysicsSettings::PhysicalSurfaces`; that every foot_type, armor_class, weapon_class and voice profile named by data
  exists; that fallback chains end with no cycles; ranges (pitch 0.5-2, chance 0-1, gaps >= 0); and that every cue loads.
  Each failure logs `Error` (Rule 6), the count goes into the review probe JSON, and the probe fails if it is above 0.
- **Cook:** add `+DirectoriesToAlwaysStageAsUFS=(Path="../Config/Audio")` (same pattern as `../Config/LookDev`).
  The validator rejects any cue path outside `/Game/Audio/`, which is already `DirectoriesToAlwaysCook`, so string-only
  paths still cook. `tools/check_sound_data.py` (`run_checks -Logic`, no Unreal) checks that each cue path has a tracked
  `Content/...uasset` and that the ini surface names match the JSON.

## 8. Adding content (data plus cues, no code)
- **Surface:** add a `+PhysicalSurfaces` line and its key in `SurfaceFootsteps.json` (with `fallback`), map the floor MI
  in `material_surfaces`, then run the PM builder. Note: this ini line is the one non-JSON edit.
- **Armor:** set `armor_class` on the `GearCatalog.json` item. A new class adds one `ArmorFoleyProfiles.json` entry and
  one `armor_to_hit_material` row.
- **Weapon:** set `WeaponClass` on the DA. A new class adds one `weapon_classes` entry with a `fallback`.
- **Creature:** set `VoiceProfile`, `FootType` and `ArmorClass` on the archetype, then add one profile entry.
- **Cues:** import the waves under `/Game/Audio/...` (the ElevenLabsCues.json importer, unchanged) and list the paths.

## 9. Struct sketches (AshenCombat/Public/AshenSoundTypes.h)
```cpp
USTRUCT() struct FAshenCuePool {                // the shared leaf
  TArray<TSoftObjectPtr<USoundWave>> Cues;      // "cues" (string paths, must start /Game/Audio/)
  float Volume = 1.f;                           // "volume"
  FVector2f PitchRange = {0.97f, 1.03f};        // "pitch_range": [min, max]
  float VolumeJitter = 0.f;                     // "volume_jitter" (+/- fraction)
  int32 NoRepeatHistory = 1;                    // "no_repeat_history"
  float FalloffCm = 0.f;                        // "falloff_cm" (0 = SA_Combat_3D)
};
USTRUCT() struct FAshenFootstepSet : public FAshenCuePool { FAshenCuePool Run, Land; };  // empty Run -> base, Land -> Run
USTRUCT() struct FAshenFootType   { FName Fallback; float StrideCm = 70.f; float PackGapSec = 0.f;
                                    TMap<FName, FAshenFootstepSet> Surfaces; };          // key = EPhysicalSurface name
USTRUCT() struct FAshenSurfaceDef { FName Fallback; };
USTRUCT() struct FAshenArmorFoley { FName Fallback; FAshenCuePool MoveStart, MoveStop, Heavy, Dodge, Jump, StepLayer;
                                    float MoveCooldownSec = 2.8f, HeavyCooldownSec = 1.f, StepLayerPackGapSec = 0.f; };
USTRUCT() struct FAshenWeaponSounds { FName Fallback; TMap<FName, FAshenCuePool> Events;
                                      TMap<FName, FAshenFootstepSet> Hits; };            // hit_material -> pool (+Run = heavy)
USTRUCT() struct FAshenVoiceEvent : public FAshenCuePool { float PlayChance = 1.f, CooldownSec = 0.f;
                                    FName PackGroup; float PackGapSec = 0.f; int32 MaxPackVoices = 0; FVector2f IntervalSec; };
USTRUCT() struct FAshenVoiceProfile { FName Fallback; TMap<FName, FAshenVoiceEvent> Events; };
// New fields on existing types: UAshenEnemyArchetype {FootType, ArmorClass, HitMaterial, VoiceProfile, FootPlantSource};
// FAshenGearTableRow {ArmorClass, FootType}; UWeaponDataAsset {WeaponClass}; UAshenSkillDataAsset {WeaponClass};
// AAshenDestructibleProp {HitMaterial}.
```
`FAshenWeaponSounds.Hits` reuses `FAshenFootstepSet` so a heavy hit is that set's `Run` pool. Kael may prefer a
named `Heavy` field.

## 10. Migration (audit sections -> replacement)
| Audit lines | Replaced by | Deleted |
|---|---|---|
| Player rows (AshenCharacter, FP rig) | foot component + `ResolveFootstep` / `ResolveFoley` | `SFX_Footstep*`, `SFX_ArmorFoley*`, bob-phase steps, constructor paths |
| CombatComponent 1183-1193, 1537-1557, 2151; Subsystem 157-171, 212-221, 518-536; CombatAudioConfig.h:18 | `ResolveImpact` + hit material resolution | `IsMetalArmorHit`, `bHasMetal*`, `ResolveSurfaceImpactEvent`, material values in the event enum, `DefaultEventSounds`, `SFX_*` on weapons |
| Archetype 535-539, VisualProfile 213-216, VisualsComponent 336-339 / 689-695, AIBuilder 410-411 / 494-495 | Chest/Helm armor_class or archetype `ArmorClass` | **`bMetalBodyArmor`, `bMetalHelm`, `bHasMetalArmor`, `bHasMetalHelm`** |
| EnemyAudioComponent, VisualProfile 33-128 / 274-288, AIBuilder 340-377 / 444-447 / 518-521 | `CreatureVoiceProfiles.json` + foot component | `FAshenCreatureSoundSet`, `FeralRoar*`, `SetGoblinCreatureSounds` and all builder cue writes |
| EnemyCharacter 263-265 / 1217-1238; VisualsComponent 804-955 | voice `windup` + weapon class events/hits (troll maul = `heavy`) | `Role*SFX`, `SafeLoadSound`, role switch |
| Spell rows (archetype CastSFX, projectile, abilities, skill defaults) | weapon classes `fireball`, `cinderball`, per-skill classes | `CastSFX`, `ImpactSFX`, `SFX_Cast`, `SFX_Impact`, the 6 ability constants |
| DestructibleProp 135 / 235 | prop `HitMaterial` + `prop_shatter` event | HitWood / PropShatter constants and cooldowns |
| combat_foundations.py 207-399, setup_fab_1p 29-344, Pillar2 1469-1488 | pools list waves directly | SC_Ashen_Fab_* and MS_Ashen_* combat cues and their builders (keep Mix/attenuation/concurrency) |
| Ambient/UI (brazier, torch, soul shard) | out of the four files: path becomes a UPROPERTY set by the room/hub builder | C++ path literals |
| Review probe labels | unchanged (`Creature.Step`, `Creature.Vocal.*`, `Player.Step.*`) | nothing |

## 11. Tests (new file `Tests/AshenSoundLayerTests.cpp`, fixture JSON through `LoadFromStrings`)
- `Footstep.ClawOnWetStone` picks `claw/WetStone`; `Footstep.UnknownPairFallsBack` (`claw/Gravel` -> `claw/Stone`,
  exactly one Warning over 2 calls); `Footstep.TraceReadsPhysMat` (test world, PM_WetStone cube -> WetStone).
- `Foley.PlateChest` picks plate; plate chest with cloth legs picks plate; no chest picks cloth.
- `Impact.BladeOnMail` picks `blade/mail`; a head bone under a mail helm uses the helm; `Impact.WallStone` picks stone
  (today HIT_STONE plays the armor cue, `ue5_build_combat_foundations_assets.py:388`); unknown pair falls back and logs.
- `Voice.PackCap`: a pack of 6 never has more than `max_pack_voices`; chance 0 and 1; cooldown; no repeat within the history.
- `Voice.GoblinMatchesToday`: Goblin profile equals the current builder values (0.38, 3.0 s, 8-14 s, 0.55, 1200 cm).
- `Registry.ValidatorFails` (unknown surface, cycle, bad range, cue outside /Game/Audio), plus real files with 0 errors
  and every cue loading; `Net.HitMaterialIndexRoundTrip`.
- **Rule-5 (separate `[RULE-5 REVIEW]` commit):** `AshenCombat.Audio.FleshVsMetalFireballAndCreatureSounds`
  (`AshenCombatTests.cpp:5524-5673`: bMetal*, IsMetalArmorHit, CreatureSounds counts, FeralRoar values, fireball path
  equality) is rewritten against the registry. The FeralRoarSFX bind check at `:4882` becomes "aggro event exists".
  `tools/expected_tests.txt` gains the new names. `PickNoRepeat` and `RollSwingVocal` assertions stay.

## 12. Work order and file overlap
1. Registry, structs, JSON, validator, tests, `check_sound_data.py`: new files only. `Config/DefaultGame.ini` (UFS line)
   overlaps **fireball-look** (uncommitted edits).
2. Physical surfaces: `DefaultEngine.ini`, the PM builder, floor MI assets (LFS lock). No overlap.
3. Footsteps and foley: `AshenEnemyAudioComponent`, `AshenFirstPersonRigComponent`, `AshenCharacter.cpp/.h` (overlap
   **fireball-look**), `AshenEnemyArchetype.h` (overlap **goblin stage 2**), `ue5_apply_locomotion_markers.py` and
   `Goblin_Locomotion.json` (exist only on **goblin stage 2**; must land after it), `GearCatalog.json`, `AshenGearTypes.h`.
4. Voices: `AshenEnemyVisualProfile.h`, `AshenEnemyVisualsComponent.cpp`, `AshenEnemyCharacter.cpp/.h` and
   `AshenEnemyAIBuilder.cpp` (overlap **goblin stage 2**).
5. Weapons and impacts: `AshenCombatComponent`, `AshenAudioSubsystem`, `AshenCombatAudioConfig.h`, `WeaponDataAsset`,
   `AshenDestructibleProp`, `ue5_build_combat_foundations_assets.py` (overlap **fireball-look**), `ue5_setup_fab_1p_vfx_sfx.py`.
6. Spells: `AshenFireballProjectile`, `AshenGameplayAbility` (overlap **fireball-look**), `AshenSkillDataAsset`.

Both branches also touch `Tests/AshenCombatTests.cpp` and `tools/expected_tests.txt`. Only the Rule-5 commit
edits the former. Goblin stage 2 also edits `AshenEnemyAnimInstance.*`, `AshenEnemyAnimBuilder.cpp` and
`AshenReviewSubsystem.cpp`; this layer edits only `AshenReviewSubsystem.cpp` (the validator count). Start stages 1-2 now;
stages 3-4 after goblin stage 2 lands; stages 5-6 after fireball-look lands.

## 13. Open questions for Tychus
1. Is "mixed armor = Chest only" enough, or should a mail coif or plate legs add a `step_layer` later?
2. Foot types `barefoot`, `claw`, `boot`, `armored_boot`: is goblin `claw` separate from `barefoot`?
3. Which (foot, surface) cells get takes for Milestone A, and how many per cell? The rest ride the logged fallback.
4. `cloth_leather` hits: flesh takes plus a cloth layer, or their own takes? (RB2: the padded coat must sound like a body.)
5. `max_pack_voices` for goblins: proposed 2 for attack/windup/chatter, 2 for hurt, no cap for death.
6. SC_Ashen_Fab_* retirement: copy each cue's pitch/volume ranges 1:1 into pools first (no audible change), then tune?
7. Crypt floor: all WetStone, or Stone with wet patches (needs per-area materials)?
