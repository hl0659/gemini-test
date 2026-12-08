// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenEnemyCharacter.h"
#include "AshenTrainingDummy.generated.h"

UENUM(BlueprintType)
enum class EAshenDummyMode : uint8
{
	/** Stands still, absorbs full combat pipeline (damage, blood, sparks, posture break, kick knockback, lethal/dismember), auto-respawns. */
	PassiveStrike UMETA(DisplayName = "Passive Strike Dummy"),

	/** Rooted in place (never chases). Only throws rhythmic telegraphed swings when a player steps inside SparEngageRadiusCm. */
	ParrySparring UMETA(DisplayName = "Stationary Parry/Block Sparring Dummy")
};

/**
 * Combat Test Room training & sparring dummy built on AAshenEnemyCharacter so every real combat path
 * (swept blade traces, real bone hits, Vefects blood, CGHOW sparks, posture break, Kick knockback/ragdoll,
 * and lethal dismemberment) is exercised identically to live enemies, without AI chasing or wave interference.
 */
UCLASS()
class ASHENCOMBAT_API AAshenTrainingDummy : public AAshenEnemyCharacter
{
	GENERATED_BODY()

public:
	AAshenTrainingDummy();

	virtual bool IsTrainingDummy() const override { return true; }
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Resets this dummy cleanly back onto its station pad with full vitals. */
	UFUNCTION(BlueprintCallable, Category = "TrainingDummy")
	void ResetToStation();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy")
	EAshenDummyMode DummyMode = EAshenDummyMode::PassiveStrike;

	/** Delay (s) before a slain dummy auto-respawns cleanly on its station pad. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy", meta = (ClampMin = "0.5"))
	float AutoRespawnSeconds = 3.0f;

	/** Idle time (s) without taking damage before a standing dummy restores full HP & Posture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy", meta = (ClampMin = "1.0"))
	float AutoHealIdleSeconds = 5.0f;

	/** Proximity radius (cm) inside which a ParrySparring dummy begins throwing telegraphed swings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy|Sparring", meta = (ClampMin = "80.0"))
	float SparEngageRadiusCm = 240.f;

	/** Hysteresis exit radius (cm) beyond which a ParrySparring dummy lowers its sword and waits quietly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy|Sparring", meta = (ClampMin = "100.0"))
	float SparDisengageRadiusCm = 270.f;

	/** Pause (s) between rhythmic telegraphed sparring swings while the player stands inside the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrainingDummy|Sparring", meta = (ClampMin = "0.6"))
	float SparSwingIntervalSeconds = 1.25f;

	/** True when a player is currently inside the ParrySparring engagement ring. */
	bool IsPlayerInSparRing() const { return bPlayerInSparRing; }

	/** Number of hits absorbed since last reset (useful for telemetry & automated tests). */
	int32 GetHitsAbsorbedCount() const { return HitsAbsorbedCount; }

protected:
	void ConfigureDummyStatsAndProfile();
	void HandleDummyReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);

	FTransform StationHomeTransform = FTransform::Identity;
	bool bHomeCaptured = false;
	bool bPlayerInSparRing = false;
	float DefeatedRespawnElapsed = 0.f;
	float TimeSinceLastHit = 0.f;
	float SparSwingCooldown = 0.70f;
	int32 SparPatternIndex = 0;
	int32 HitsAbsorbedCount = 0;
};
