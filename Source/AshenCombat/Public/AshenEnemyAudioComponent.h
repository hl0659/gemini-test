// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatComponent.h"
#include "Components/ActorComponent.h"
#include "AshenEnemyAudioComponent.generated.h"

class AAshenEnemyCharacter;
class USoundBase;
struct FAshenCreatureSoundSet;

UENUM()
enum class EAshenCreatureVocal : uint8
{
	Attack,
	Windup,
	Hurt,
	Death,
	Chatter
};

/**
 * Creature vocals and footsteps for AAshenEnemyCharacter, from FAshenCreatureSoundSet data (UAshenEnemyVisualProfile::CreatureSounds).
 * - Attack / Windup: from the combat phase broadcast (runs on server and clients from the replicated attack state). Each plays with
 *   its data chance (rolled from the replicated swing index); a swing whose Windup played skips its Attack bark.
 * - Windup / Attack / Chatter share one pack-wide gap (PackVocalGapSec); Hurt has its own gap, Death none.
 * - Hurt / Death / Chatter: decided on the server (cooldowns, pack-wide gaps), played everywhere through an unreliable multicast.
 * - Footsteps: local cosmetic, one step per StrideCm walked on the ground (speed-based stride fallback, no clip notifies yet),
 *   limited pack-wide by StepPackGapSec.
 * Every sound goes through UAshenAudioSubsystem::PlayLabeledSound with a "Creature.*" telemetry label (the review probe counts them).
 */
UCLASS(ClassGroup = (Ashen))
class ASHENCOMBAT_API UAshenEnemyAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenEnemyAudioComponent();

	/** Loads the set's sounds (setup time, never mid-combat). Null or empty set = silent creature. Missing assets log an error. */
	void Configure(const FAshenCreatureSoundSet* Set);

	bool HasVocals() const;
	bool HasFootsteps() const { return Footsteps.Num() > 0; }

	/**
	 * Deterministic chance roll for a swing's Windup/Attack vocal. SwingSeed comes from the replicated swing index and
	 * CreatureSeed from the replicated per-creature VocalSeed, so every machine agrees and pack members don't roll in lockstep.
	 */
	static bool RollSwingVocal(EAshenCreatureVocal Kind, int32 SwingSeed, int32 CreatureSeed, float Chance);

	/** Telemetry label for a vocal kind ("Creature.Vocal.Attack" ...). */
	static const TCHAR* VocalLabel(EAshenCreatureVocal Kind);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Server: plays the vocal on every machine (Death always; Hurt/Chatter after their cooldown checks). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayVocal(EAshenCreatureVocal Kind, int32 Seed);

private:
	AAshenEnemyCharacter* GetEnemyOwner() const;
	void HandlePhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	/** Returns true if the vocal started (false: no sound, defeated, or the pack vocal slot was taken). */
	bool PlayVocalLocal(EAshenCreatureVocal Kind, int32 Seed);
	void TickFootsteps(float DeltaTime);
	/** Pack-limited gear rattle (silent when the set has none). */
	void PlayGearRattle();
	void TickChatter(float DeltaTime);
	TArray<TObjectPtr<USoundBase>>* VocalList(EAshenCreatureVocal Kind);

	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> AttackVocals;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> WindupVocals;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> HurtVocals;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> DeathVocals;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> ChatterVocals;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Footsteps;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> GearRattle;

	float StrideCm = 70.f;
	float FootstepVolume = 0.8f;
	float VocalVolume = 1.f;
	float VocalPitchMin = 0.95f;
	float VocalPitchMax = 1.07f;
	float HurtCooldownSec = 0.9f;
	float HurtPackGapSec = 0.25f;
	float ChatterIntervalMinSec = 3.5f;
	float ChatterIntervalMaxSec = 7.f;
	float ChatterPackGapSec = 1.6f;
	float PackVocalGapSec = 0.f;
	float AttackVocalChance = 1.f;
	float WindupVocalChance = 1.f;
	float VocalFalloffCm = 0.f;
	float StepPackGapSec = 0.f;
	float GearRattleVolume = 0.32f;
	float GearRattlePackGapSec = 1.f;
	float GearRattleFalloffCm = 1000.f;
	int32 LastGearRattleIndex = INDEX_NONE;
	int32 LastWindupVocalSeed = INDEX_NONE;

	/** Per-creature seed for the swing vocal rolls, picked by the server at BeginPlay (every goblin starts at swing index 0). */
	UPROPERTY(Replicated)
	int32 VocalSeed = 0;  // swing seed whose Windup vocal played (its Attack bark is skipped)

	TArray<int32> LastVocalIndex;      // per EAshenCreatureVocal, for no-immediate-repeat
	int32 LastFootstepIndex = INDEX_NONE;
	float StrideAccumCm = 0.f;
	double LastHurtTimeSec = -1000.0;
	float ChatterCountdownSec = 0.f;
	bool bDeathVocalPlayed = false;
	FRandomStream Stream;
};
