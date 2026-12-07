// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshenEnemyArchetype.generated.h"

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

/** Per-archetype stagger/flinch-lock resistance policy (intended to replace FAshenDuelWaveConfig flinch fields in Phase 3 wiring). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenPoisePolicy
{
	GENERATED_BODY()

	/** Fodder flinches on light attacks; elites/tanks require heavies or posture break. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise")
	bool bFlinchesOnLight = true;

	/** Maximum consecutive flinches inside FlinchWindowSec before brief hyper-armor/break triggers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MaxConsecutiveFlinches = 2;

	/** Rolling time window (seconds) for counting consecutive flinches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise", meta = (ClampMin = "0.5"))
	float FlinchWindowSec = 2.5f;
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
};

/**
 * Phase 3 DataAsset for AI party role metadata, spacing, poise policy, and human-like reaction bounds.
 * Not wired into legacy AAshenAIController yet; replaces legacy AI-behavior fields on FAshenDuelWaveConfig once wired.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenEnemyArchetype : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Single source of truth for party role (AI.Role.Frontliner / Skirmisher / Ranged / Support). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Role")
	FGameplayTag RoleTag;

	/** Default spatial ring band this archetype requests around a target. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning")
	EAshenSlotKind PreferredSlot = EAshenSlotKind::Front;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning", meta = (ClampMin = "50.0"))
	float PreferredSpacingMinCm = 140.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Positioning", meta = (ClampMin = "50.0"))
	float PreferredSpacingMaxCm = 240.f;

	/** Human-like perception/reaction lower bound (>= 0.15 s so AI never frame-1 input-reads). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reaction", meta = (ClampMin = "0.15"))
	float ReactionDelayMinSec = 0.20f;

	/** Human-like perception/reaction upper bound. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Reaction", meta = (ClampMin = "0.15"))
	float ReactionDelayMaxSec = 0.35f;

	/** Morale courage factor [0..1] (goblin packs check morale; elites typically 1.0). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Morale", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Courage = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Poise")
	FAshenPoisePolicy PoisePolicy;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attacks")
	TArray<FAshenArchetypeAttack> Attacks;

	/** Runtime & test validation: returns false with a clear reason if any invariant is violated. */
	bool Validate(FString& OutError) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
