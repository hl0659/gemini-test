// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshenEnemyArchetype.generated.h"

class UAnimMontage;
class USoundBase;

/** Visual/rig family an archetype spawns as (legacy monster roles keep their A3/A4 visual + lunge paths). */
UENUM(BlueprintType)
enum class EAshenEnemyRole : uint8
{
	RivalSwordsman  UMETA(DisplayName = "Rival Knight"),
	RivalPyromancer UMETA(DisplayName = "Rival Pyromancer"),
	PackSwarmer     UMETA(DisplayName = "Ash Hound (Pack Swarmer)"),
	HeavyBrute      UMETA(DisplayName = "Highland Troll (Heavy Brute)"),
	DungeonMiniBoss UMETA(DisplayName = "Cairn Vault Guardian (Mini-Boss)"),
	Goblin          UMETA(DisplayName = "Goblin (Nocturnal Swarmer)")
};

/** Attack token pool category governed by UAshenCombatDirectorSubsystem. */
UENUM(BlueprintType)
enum class EAshenTokenKind : uint8
{
	Light   UMETA(DisplayName = "Light"),
	Heavy   UMETA(DisplayName = "Heavy"),
	Special UMETA(DisplayName = "Special")
};

/** Spatial ring slot band around a combat target. */
UENUM(BlueprintType)
enum class EAshenSlotKind : uint8
{
	Front  UMETA(DisplayName = "Front"),
	Flank  UMETA(DisplayName = "Flank"),
	Ranged UMETA(DisplayName = "Ranged"),
	Wait   UMETA(DisplayName = "Wait")
};

/** Per-archetype stagger/flinch-lock resistance policy (sole source; FAshenDuelWaveConfig deleted in A2 Branch 2). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenPoisePolicy
{
	GENERATED_BODY()

	/** Fodder flinches on light attacks; elites/tanks require heavies or posture break. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise")
	bool bFlinchesOnLight = true;

	/** Flinches allowed inside FlinchWindowSec before poise kicks in (0 = unlimited; only valid with bFlinchesOnLight=false). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0", ClampMax = "10"))
	int32 MaxConsecutiveFlinches = 2;

	/** Rolling time window (seconds) for counting consecutive flinches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0.5"))
	float FlinchWindowSec = 2.0f;

	/** Seconds of flinch immunity once the budget is spent (heavies/posture breaks still land). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0.0"))
	float PoiseSec = 1.2f;
};

/**
 * AI-facing attack descriptor referencing an existing combat/skill GameplayTag.
 * Does NOT duplicate damage or phase-duration numbers from WeaponDataAsset (AGENTS.md Rule 7).
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenArchetypeAttack
{
	GENERATED_BODY()

	/** GameplayTag identifying the attack vector or GAS ability (e.g. Combat.Attack.SlashLeft). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack")
	FGameplayTag AttackTag;

	/** Director token pool required while executing Windup -> Active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack")
	EAshenTokenKind TokenKind = EAshenTokenKind::Light;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float RangeMinCm = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "10.0"))
	float RangeMaxCm = 210.f;

	/** Maximum angle off target facing (degrees) where this attack is valid. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "5.0", ClampMax = "180.0"))
	float ConeHalfAngleDeg = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.1"))
	float CooldownSec = 1.2f;

	/** True for flanker/opportunist punishes that wait for a target opening. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack")
	bool bRequiresOpening = false;

	/** True for gap-closers (e.g. root-motion Thrust lunge) used when outside normal melee reach. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack")
	bool bIsGapCloser = false;

	/** Relative pick weight among the attacks valid at the current distance. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float SelectionWeight = 1.f;

	/**
	 * AoE blast clearance radius around the target (cm). When the caster's archetype sets bRespectsFriendlyFire=true,
	 * living allies inside this radius block this spell so disciplined casters hold fire or pick an ally-safe spell.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spell|FriendlyFire", meta = (ClampMin = "0.0"))
	float FriendlyFireSplashRadiusCm = 0.f;

	/**
	 * Direct-projectile corridor clearance radius along caster -> target (cm). Living allies inside this cylinder
	 * block direct shots when bRespectsFriendlyFire=true and trigger lateral sightline-seeking.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spell|FriendlyFire", meta = (ClampMin = "0.0"))
	float ProjectileCorridorRadiusCm = 0.f;

	/** True for direct-fire projectiles/beams that require unobstructed sightlines (false for wards/buffs/indirect zones). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spell|FriendlyFire")
	bool bRequiresClearSightline = false;
};

/**
 * Feral pack skirmish movement (goblins): at most MaxEngagers creatures fight the target at once, each from its own
 * strike position (UAshenCombatDirectorSubsystem::RequestEngage), and pull back after a few strikes so others swap in.
 * The rest circle in their own angular sector round the target (RequestOrbitSector: spread over the open floor, flanks
 * and rear before the front), on alternating inner/outer rings, swaying round it and feinting in and out, and face the
 * target loosely (own yaw offset, lag, body turned toward its movement) instead of locking dead-on.
 * Read by FAshenST_MoveToSlot / FAshenST_MeleeAttack and AAshenAIController::FaceTargetLoosely. Off by default.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenPackSkirmishTuning
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish")
	bool bEnabled = false;

	/** Circling ring band: inner/outer neighbours sit at 20 % / 80 % of [Min, Max], jittered by a re-roll every RingRerollSec. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "100.0"))
	float RingRadiusMinCm = 400.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "100.0"))
	float RingRadiusMaxCm = 700.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.5"))
	float RingRerollSecMin = 2.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.5"))
	float RingRerollSecMax = 5.5f;
	/** How far ahead along the ring the next goal sits (degrees). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "5.0", ClampMax = "90.0"))
	float OrbitStepDeg = 32.f;
	/** Orbit direction flips after a random time in [Min, Max] (or at once when a wall blocks the way). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.5"))
	float OrbitFlipSecMin = 2.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.5"))
	float OrbitFlipSecMax = 5.0f;
	/** Orbit speed as a fraction of WalkSpeed (a stalking prowl; never faster than the archetype's own speeds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float OrbitSpeedScale = 0.6f;
	/** Orbit goals are pushed away from packmates closer than this. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.0"))
	float AllySpacingCm = 210.f;
	/** Detour Crowd separation weight while skirmishing (agents steer off each other's bodies, not just goals). 0 = off. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float CrowdSeparationWeight = 3.f;

	/** A feint darts FeintInCm toward the target (never inside melee reach) for FeintSec at ChaseSpeed, then backs out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Feint", meta = (ClampMin = "0.5"))
	float FeintIntervalSecMin = 2.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Feint", meta = (ClampMin = "0.5"))
	float FeintIntervalSecMax = 5.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Feint", meta = (ClampMin = "0.0"))
	float FeintInCm = 260.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Feint", meta = (ClampMin = "0.1"))
	float FeintSec = 0.55f;

	/** Loose facing: a per-creature yaw offset of [Min, Max] degrees (random side), re-rolled every [Min, Max] seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float FacingOffsetDegMin = 8.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float FacingOffsetDegMax = 24.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.5"))
	float FacingRerollSecMin = 1.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.5"))
	float FacingRerollSecMax = 3.5f;
	/** Turn rate toward the desired yaw (RInterpTo speed; the old perfect facing used 14). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.5"))
	float FacingInterpSpeed = 5.f;
	/** While moving, the body turns this fraction of the way toward the movement direction, capped at MoveFacingMaxDeg. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MoveFacingWeight = 0.45f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Facing", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MoveFacingMaxDeg = 45.f;

	/** Fighters at once per target (fewer where the floor round the target is tight: half its open strike positions). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxEngagers = 3;
	/** An engager pulls back to the circling pack after [Min, Max] strikes (or EngageMaxSec), then waits EngageCooldownSec. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "1"))
	int32 EngageStrikesMin = 1;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "1"))
	int32 EngageStrikesMax = 3;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "0.5"))
	float EngageMaxSec = 6.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "0.0"))
	float EngageCooldownSecMin = 2.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Engage", meta = (ClampMin = "0.0"))
	float EngageCooldownSecMax = 4.f;
	/** Circlers keep out of the target's front cone (half-angle) when the open floor allows: they wrap flanks and rear. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float FrontConeDeg = 30.f;
	/** A circler sways round its sector up to this fraction of the sector half-width each way. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish|Orbit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OrbitSwayFraction = 0.7f;

	/** Seconds between nav path checks to the target (a partial path = unreachable: circle, don't park at the path end). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skirmish", meta = (ClampMin = "0.2"))
	float ReachCheckSec = 0.6f;
};

/** Which root-motion turn-in-place clip to play (None = keep the normal turn-while-moving). */
UENUM(BlueprintType)
enum class EAshenTurnInPlaceChoice : uint8
{
	None,
	Left90,
	Right90,
	Left180,
	Right180,
};

/**
 * Turn in place: at idle/prowl speed, a target more than ThresholdDeg off the creature's facing plays a root-motion
 * turn montage (90 or 180, left or right) instead of spinning the capsule. Written by UAshenEnemyAIBuilder from
 * Config/Animation/<Id>_Locomotion.json turn_in_place (one source); off by default.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenTurnInPlaceTuning
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace")
	bool bEnabled = false;
	/** |target yaw - facing| above this plays a turn; below it the normal turn-while-moving keeps going. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace", meta = (ClampMin = "1.0", ClampMax = "179.0"))
	float ThresholdDeg = 60.f;
	/** At or above this offset the 180 clip plays, else the 90 clip. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace", meta = (ClampMin = "1.0", ClampMax = "179.0"))
	float Use180AboveDeg = 135.f;
	/** Turns only start at or below this ground speed (idle or prowl, never mid-chase). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace", meta = (ClampMin = "0.0"))
	float MaxSpeedCmS = 0.f;
	/** Seconds after a turn ends before another may start. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace", meta = (ClampMin = "0.0"))
	float CooldownSec = 0.35f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace")
	TSoftObjectPtr<UAnimMontage> Left90;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace")
	TSoftObjectPtr<UAnimMontage> Right90;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace")
	TSoftObjectPtr<UAnimMontage> Left180;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TurnInPlace")
	TSoftObjectPtr<UAnimMontage> Right180;

	/** DeltaYawDeg = target yaw - facing yaw (UE yaw: positive = target to the right). None below the threshold or when off. */
	EAshenTurnInPlaceChoice Select(float DeltaYawDeg) const;
	const TSoftObjectPtr<UAnimMontage>& MontageFor(EAshenTurnInPlaceChoice Choice) const;
};

/**
 * Optional future world stats & skill-loadout modifiers fed into UAshenEnemyArchetype::EvaluateTemperament.
 * All defaults are neutral: a default-constructed context yields the archetype's own authored metrics.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenArchetypeStatContext
{
	GENERATED_BODY()

	/** Additive Aggression shift from world stats (floor difficulty, morale, enrage...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AggressionBonus = 0.f;

	/** Additive Defense shift from world stats or skill loadout (shield skill, guard stance...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float DefenseBonus = 0.f;

	/** Skill-loadout attack cadence multiplier (>1 = faster cadence). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats", meta = (ClampMin = "0.25"))
	float AttackCadenceMultiplier = 1.f;

	/** Additive combo continuation chance from skill loadout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float ComboChanceBonus = 0.f;

	/** Additive feint chance from skill loadout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float FeintChanceBonus = 0.f;

	/** Runtime pressure input: flinches taken inside the poise window ("block the combo you're eating"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Runtime", meta = (ClampMin = "0"))
	int32 RecentFlinches = 0;

	bool IsNeutral() const;
};

/** Deterministic output of UAshenEnemyArchetype::EvaluateTemperament (all probabilities in [0,1]). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenEffectiveTemperament
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Temperament") float Aggression = 0.5f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Temperament") float Defense = 0.5f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cadence") float AttackCooldownMinSec = 1.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cadence") float AttackCooldownMaxSec = 1.5f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Offense") int32 MaxComboLength = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Offense") float ComboContinueChance = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Offense") float FeintChance = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Offense") float GapCloserEagerness = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Defense") float ReactiveBlockChance = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Defense") float PostAttackBlockChance = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Defense") float DodgeChance = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Defense") float BlockHoldSec = 0.8f;
};

/**
 * Sole source of truth for enemy AI temperament, poise/timing, vitals, and visual identity (AGENTS.md Rule 7).
 * Authored on disk under /Game/Data/AI/DA_Archetype_* by UAshenEnemyAIBuilder (tools/ue5_build_enemy_ai_assets.py).
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenEnemyArchetype : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// --- Identity ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FString DisplayName = TEXT("RIVAL KNIGHT");

	/** Rig/visual family (humanoid Enemy3P AnimBP vs legacy monster path). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	EAshenEnemyRole EnemyRole = EAshenEnemyRole::RivalSwordsman;

	/** Single source of truth for party role (AI.Role.Frontliner / Skirmisher / Ranged / Support). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Role")
	FGameplayTag RoleTag;

	// --- Temperament (pure data; see EvaluateTemperament) ---
	/** 0 = patient/hesitant, 1 = relentless pressure (cadence, combos, feints, gap-closers). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Aggression = 0.5f;

	/** 0 = never guards, 1 = reads and blocks almost everything (reactive/post-attack block, dodge). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Defense = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ComboWeight = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "1", ClampMax = "4"))
	int32 MaxComboLength = 2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FeintWeight = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GapCloserWeight = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlockWeight = 0.5f;

	/** Exposed for the temperament evaluator; enemy dodge-step needs an approved anim before it is executed (A3). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeWeight = 0.f;

	/** Extra reactive-block chance per flinch taken inside the flinch window. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Temperament", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PressureBlockChancePerFlinch = 0.30f;

	// --- Positioning ---
	/** Default spatial ring band this archetype requests around a target. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning")
	EAshenSlotKind PreferredSlot = EAshenSlotKind::Front;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning", meta = (ClampMin = "50.0"))
	float PreferredSpacingMinCm = 140.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning", meta = (ClampMin = "50.0"))
	float PreferredSpacingMaxCm = 240.f;

	// --- Reaction (human-like; never frame-1 input reading) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reaction", meta = (ClampMin = "0.15"))
	float ReactionDelayMinSec = 0.20f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reaction", meta = (ClampMin = "0.15"))
	float ReactionDelayMaxSec = 0.35f;

	/** Morale courage factor [0..1] (goblin packs check morale; elites typically 1.0). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Morale", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Courage = 0.7f;

	// --- Species / Pack Behavior Policy ---
	/** True ONLY for human Rival Climbers that speak English squad barks from DT_AshenSquadBarks (default false for monsters/goblins). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	bool bUsesHumanSquadBarks = false;

	/** True for Rival Skirmishers that run wide peripheral flanking orbits around Frontliners (false for melee goblin packs). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	bool bUseWideFlankOrbit = false;

	/** True for pack swarmers (Goblins / Ash Hounds) that can claim open Front slots when Flank slots are full instead of parking on Wait. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	bool bCanUseFrontSlotsAsFallback = false;

	/** True for feral pack creatures that emit an initial detection roar and chase-rally roar (AM_Goblin_Shout + feral vocal cue). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	bool bUsesFeralPackRoar = false;

	/** True for cowardly packs that run the deterministic seeded 50/50 morale break (flee vs regroup+reinforcements) at <=50% survivors. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	bool bChecksPackMorale = false;

	/** Feral pack skirmish movement and loose facing (goblins); off = the slot/strafe movement and perfect facing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	FAshenPackSkirmishTuning PackSkirmish;

	/** Root-motion turn in place at idle/prowl when the target is far off facing (goblins; data from the locomotion JSON). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behavior")
	FAshenTurnInPlaceTuning TurnInPlace;

	/** Data-driven corpse loot table for this archetype (sole source of truth; authored under /Game/Data/AI/DA_LootTable_*). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	TSoftObjectPtr<class UAshenLootTableDataAsset> LootTable;

	// --- Honest timing & poise ---
	/** Seconds between the parry tell and the strike becoming Active (fixed lead, not a windup fraction). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.0"))
	float TellLeadSec = 0.42f;

	/** A planned feint fires at this windup fraction when no tell lead is configured. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Timing", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float FeintWindupFraction = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise")
	FAshenPoisePolicy PoisePolicy;

	// --- Vitals & combat scaling ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "1.0"))
	float MaxHealth = 108.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "1.0"))
	float MaxPosture = 85.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "0.0"))
	float PostureRegen = 9.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "1.0"))
	float MaxStamina = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "1.0"))
	float Strength = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals", meta = (ClampMin = "1.0"))
	float Dexterity = 13.f;

	/** Footwork / circling speed (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "50.0"))
	float WalkSpeed = 155.f;

	/** Approach / pursuit speed (cm/s); must be >= WalkSpeed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "50.0"))
	float ChaseSpeed = 220.f;

	/** Shortens Active/Recovery only (Windup stays floored by TellLeadSec). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float AttackSpeedScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float PostureDamageMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat", meta = (ClampMin = "0.1"))
	float PostureBreakDuration = 2.0f;

	// --- Ranged caster (Fireball Mage) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged")
	bool bIsRangedCaster = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "100.0"))
	float RangedCastMinCm = 280.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "100.0"))
	float RangedCastMaxCm = 1200.f;

	/** Player closer than this rushes the caster: it retreats and publishes RushedBackliner so frontliners peel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "100.0"))
	float RushDistanceCm = 400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.5"))
	float RangedCastCooldownMinSec = 3.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.5"))
	float RangedCastCooldownMaxSec = 4.6f;

	/**
	 * True for disciplined casters (Rival Climber mages) who avoid blowing up allies with AoE/corridor spells and
	 * actively seek open sightlines or ally-safe spells; false for reckless monsters (e.g. Goblin Shamans).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster"))
	bool bRespectsFriendlyFire = true;

	/** Deterministic seeded aim jitter (degrees) for sloppy/reckless casters (0 = precise Rival Pyromancer). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0", ClampMax = "15.0"))
	float RangedSpreadDeg = 0.f;

	/** AoE spell base damage (HP) for fireball/cinderball blasts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0"))
	float RangedSplashDamage = 18.f;

	/** AoE spell posture damage for fireball/cinderball blasts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0"))
	float RangedSplashPostureDamage = 20.f;

	/** AoE spell detonation radius (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0"))
	float RangedSplashRadiusCm = 165.f;

	/** AoE spell knockdown impulse (tuned lower on Goblin Shaman so allies get scorched/staggered without perma-flattening packs). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0"))
	float RangedSplashKnockdownForce = 210.f;

	/** AoE splash damage/posture multiplier on pack allies (UAshenCombatComponent::IsPackAlly). 1 = full; the Goblin Shaman
	 *  uses 0.25 (Hayden 2026-12-15). The player, Rival Climbers and everything else always take the full blast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster", ClampMin = "0.0", ClampMax = "1.0"))
	float RangedSplashAllyDamageMultiplier = 1.f;

	/** False: AoE splash never knocks pack allies down (the Goblin Shaman). Non-allies keep the knockdown. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "bIsRangedCaster"))
	bool bRangedSplashKnocksDownAllies = true;

	/** Fireball/Cinderball cast sound (played at the muzzle on release). Default = Tychus's ElevenLabs Fireball_Cast; art replaces the asset or points this at a new cue. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged|Audio", meta = (EditCondition = "bIsRangedCaster"))
	TSoftObjectPtr<USoundBase> CastSFX = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Ashen_Fireball_Cast.SFX_Ashen_Fireball_Cast")));

	/** Fireball/Cinderball impact sound (played on detonation). Default = Tychus's ElevenLabs Fireball_Impact. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ranged|Audio", meta = (EditCondition = "bIsRangedCaster"))
	TSoftObjectPtr<USoundBase> ImpactSFX = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/Combat/SFX_Ashen_Fireball_Impact.SFX_Ashen_Fireball_Impact")));

	// --- Support Pack Frenzy Rally (Goblin Shaman) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support")
	bool bHasPackRallyBuff = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support", meta = (EditCondition = "bHasPackRallyBuff", ClampMin = "1.0"))
	float RallyCooldownSec = 9.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support", meta = (EditCondition = "bHasPackRallyBuff", ClampMin = "100.0"))
	float RallyRadiusCm = 900.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support", meta = (EditCondition = "bHasPackRallyBuff", ClampMin = "1.0"))
	float RallyDurationSec = 6.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support", meta = (EditCondition = "bHasPackRallyBuff", ClampMin = "1.0", ClampMax = "2.0"))
	float RallyMoveSpeedMultiplier = 1.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Support", meta = (EditCondition = "bHasPackRallyBuff", ClampMin = "1.0", ClampMax = "2.0"))
	float RallyAttackSpeedMultiplier = 1.18f;

	// --- Visual distinction ---
	/** Optional data-driven visual/rig/montage profile (used by Goblin and future A4 creature upgrades; null = legacy role path). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<class UAshenEnemyVisualProfile> VisualProfile;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals", meta = (ClampMin = "0.75", ClampMax = "1.35"))
	float MeshScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	bool bShowHelm = true;

	/** Impact-audio surface, as data (not tied to any visual flag). True only if this archetype's torso gear is metal plate/mail.
	 *  Rule: a hit sounds metal only where real metal is worn. Rival Climbers wear the shared quilted gambeson (cloth) and
	 *  no shared metal chest piece exists yet, so every archetype defaults to flesh/cloth. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Surface")
	bool bMetalBodyArmor = false;

	/** True only if this archetype wears a metal helm; then head/neck bone hits sound metal (UAshenCombatComponent::IsMetalArmorHit). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Surface")
	bool bMetalHelm = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	bool bUseArmorTint = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	FLinearColor ArmorTint = FLinearColor(0.72f, 0.70f, 0.66f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	FLinearColor TrimTint = FLinearColor(0.78f, 0.72f, 0.62f, 1.f);

	// --- Attacks ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attacks")
	TArray<FAshenArchetypeAttack> Attacks;

	/**
	 * Pure, deterministic temperament evaluation (no RNG, no world access).
	 * A neutral StatCtx returns this archetype's own metrics; higher Aggression / Defense (authored or via StatCtx bonuses)
	 * monotonically shortens cadence and raises combo/feint/gap-closer, and raises block/dodge respectively.
	 */
	FAshenEffectiveTemperament EvaluateTemperament(const FAshenArchetypeStatContext& StatCtx = FAshenArchetypeStatContext()) const;

	/** Largest RangeMaxCm among non-gap-closer melee attacks (0 if none). */
	float GetMeleeReachCm() const;

	/** Runtime & test validation: returns false with a clear reason if any invariant is violated. */
	bool Validate(FString& OutError) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	/** /Game/Data/AI DataAsset object paths (authored by UAshenEnemyAIBuilder). */
	static const TCHAR* FrontlinerPath;
	static const TCHAR* SkirmisherPath;
	static const TCHAR* FireballMagePath;
	static const TCHAR* PackSwarmerPath;
	static const TCHAR* HeavyBrutePath;
	static const TCHAR* DungeonMiniBossPath;
	static const TCHAR* GoblinSwarmerPath;
	static const TCHAR* GoblinShamanPath;

	/** Default on-disk archetype path for a legacy EAshenEnemyRole (RivalSwordsman -> Frontliner, RivalPyromancer -> FireballMage). */
	static const TCHAR* GetDefaultPathForRole(EAshenEnemyRole Role);

	/** Loads the default on-disk archetype for Role; logs an error and returns nullptr if missing or invalid (Rule 6). */
	static UAshenEnemyArchetype* LoadDefaultForRole(EAshenEnemyRole Role);
};
