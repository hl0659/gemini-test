// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AshenDuelWaveDataAsset.generated.h"

/**
 * Per-wave tuning profile for the 3-Wave Combat Gauntlet
 * (Wave 1: Squire -> Wave 2: Iron Swordsman -> Wave 3: Great-Helm Champion).
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenDuelWaveConfig
{
	GENERATED_BODY()

	// --- Wave Identity ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Identity")
	int32 WaveNumber = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Identity")
	FString WaveTitle = TEXT("SQUIRE");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Identity")
	FString EnemyDisplayName = TEXT("WAVE 1: ASHEN SQUIRE");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Identity")
	FString TacticalHint = TEXT("Measured cadence, single strikes, forgiving guard.");

	// --- Vitals & Combat Scaling ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float MaxHealth = 110.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float MaxPosture = 65.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float PostureRegen = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float Strength = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float Dexterity = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float DamageMultiplier = 0.78f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float PostureDamageMultiplier = 0.80f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float AttackSpeedScale = 0.88f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Combat")
	float PostureBreakDuration = 2.40f;

	// --- Tactical AI & Footwork ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float ApproachSpeed = 285.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float CircleSpeed = 185.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float IdealDuelRangeCm = 182.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float MaxAttackRangeCm = 205.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float AttackCooldownMin = 0.90f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float AttackCooldownMax = 1.40f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	int32 MaxComboLength = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float ComboChainChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float ReactiveBlockChance = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float PostAttackBlockChance = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float BlockDurationMin = 0.60f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float BlockDurationMax = 0.90f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float FeintChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float FeintWindupFraction = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float AggressiveCloseChance = 0.20f;

	// --- Honest timing & poise (Milestone A1) ---
	/** Seconds between the parry tell (glint/HUD) and the strike becoming Active. Fixed lead, not a windup fraction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Timing", meta = (ClampMin = "0.0"))
	float TellLeadSeconds = 0.42f;

	/** Human-like delay before a reactive block/defence fires after the player starts a swing (uniform min..max). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Timing", meta = (ClampMin = "0.0"))
	float ReactionDelayMin = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Timing", meta = (ClampMin = "0.0"))
	float ReactionDelayMax = 0.34f;

	/** Extra reactive-block chance per flinch taken inside the flinch window ("block the combo you're eating"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|AI")
	float PressureBlockChancePerFlinch = 0.30f;

	/** Light hits (non-heavy, non-overhead, non-guard-break) cause a flinch at all. False for elites/brutes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Poise")
	bool bLightHitsFlinch = true;

	/** Flinches allowed inside FlinchWindowSeconds before poise kicks in (0 = unlimited). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Poise", meta = (ClampMin = "0"))
	int32 FlinchBudget = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Poise", meta = (ClampMin = "0.0"))
	float FlinchWindowSeconds = 2.0f;

	/** Seconds of flinch immunity once the budget is spent (heavies/posture breaks still land). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Poise", meta = (ClampMin = "0.0"))
	float PoiseSeconds = 1.2f;

	// --- Visual Distinction ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Visuals")
	float MeshScale = 0.95f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Visuals")
	bool bShowHelm = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Visuals")
	FLinearColor ArmorTint = FLinearColor(0.72f, 0.70f, 0.66f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Visuals")
	FLinearColor TrimTint = FLinearColor(0.78f, 0.72f, 0.62f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave|Visuals")
	bool bUseArmorTint = true;
};

/**
 * DataAsset defining the 3 escalating Gauntlet Duel Waves in C++ with built-in defaults
 * so waves operate identically with or without an editor .uasset override.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenDuelWaveDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UAshenDuelWaveDataAsset();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gauntlet")
	TArray<FAshenDuelWaveConfig> Waves;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gauntlet")
	float WaveTransitionDelaySeconds = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gauntlet")
	float WaveBannerDurationSeconds = 3.0f;

	static TArray<FAshenDuelWaveConfig> CreateDefaultWaves();

	const FAshenDuelWaveConfig* GetWaveConfig(int32 ZeroBasedIndex) const;
	int32 GetNumWaves() const { return Waves.Num(); }
};
