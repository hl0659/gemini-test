// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenDuelWaveDataAsset.h"
#include "GameFramework/GameModeBase.h"
#include "AshenGameMode.generated.h"

class AAshenEnemyCharacter;

UENUM(BlueprintType)
enum class EAshenGauntletState : uint8
{
	WaveActive,
	WaveTransition,
	GauntletVictory
};

/**
 * Combat Gauntlet GameMode managing the First-Person Knight, HUD, and 3 escalating
 * Gauntlet Duel Waves (Wave 1: Squire -> Wave 2: Iron Swordsman -> Wave 3: Great-Helm Champion).
 */
UCLASS()
class ASHENCOMBAT_API AAshenGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAshenGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Resets player vitals and restarts the currently active Gauntlet wave. */
	void RestartCurrentWave();

	/** Resets player vitals and restarts the entire 3-wave Gauntlet from Wave 1. */
	void RestartGauntlet();

	// --- Const Queries (HUD & Automation Tests) ---
	EAshenGauntletState GetGauntletState() const { return GauntletState; }
	int32 GetCurrentWaveNumber() const { return CurrentWaveIndex + 1; }
	int32 GetCurrentWaveIndex() const { return CurrentWaveIndex; }
	int32 GetTotalWaves() const { return DuelWaveData ? DuelWaveData->GetNumWaves() : 0; }
	const FAshenDuelWaveConfig* GetCurrentWaveConfig() const;
	float GetBannerTimeRemaining() const { return BannerTimer; }
	float GetTransitionTimeRemaining() const { return TransitionTimer; }
	AAshenEnemyCharacter* GetActiveDuelist() const { return ActiveDuelist.Get(); }
	UAshenDuelWaveDataAsset* GetDuelWaveData() const { return DuelWaveData; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gauntlet")
	TObjectPtr<UAshenDuelWaveDataAsset> DuelWaveData;

protected:
	void EnsureDuelWaveData();
	AAshenEnemyCharacter* FindOrSpawnDuelist();
	void StartWave(int32 WaveIndex, bool bForceRespawn = false);
	void OnCurrentWaveDefeated();
	void ResetPlayerKnightForDuel();

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenEnemyCharacter> ActiveDuelist;

	EAshenGauntletState GauntletState = EAshenGauntletState::WaveActive;
	int32 CurrentWaveIndex = 0;
	float TransitionTimer = 0.f;
	float BannerTimer = 0.f;
};
