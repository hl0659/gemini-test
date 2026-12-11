// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AshenGameMode.generated.h"

class AAshenCharacter;
class AAshenEnemyCharacter;
enum class EAshenDungeonInputAction : uint8;

/**
 * Base combat GameMode: First-Person AAshenCharacter + AAshenHUD.
 * Spawns no enemies on BeginPlay (keeping L_DungeonGym golden/smoke tests identical);
 * pressing [B] on L_DungeonGym toggles an on-demand 8-goblin nocturnal pack in the torchlit corridor.
 */
UCLASS()
class ASHENCOMBAT_API AAshenGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAshenGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	UFUNCTION(BlueprintCallable, Category = "Gym")
	bool SpawnDungeonGymGoblinPack(int32 PackSize = 8, int32 EncounterSeed = 2026);

	UFUNCTION(BlueprintCallable, Category = "Gym")
	bool SpawnDungeonGymTrollWarband(int32 EncounterSeed = 2027);

	UFUNCTION(BlueprintCallable, Category = "Gym")
	void ClearDungeonGymGoblinPack();

protected:
	void BindGymPlayer(AAshenCharacter* Knight);
	void HandleGymInputAction(EAshenDungeonInputAction Action);
	void HandleGymSquadReinforcements(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed);

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenCharacter>> GymBoundPlayers;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenEnemyCharacter>> GymGoblinPack;

	FDelegateHandle GymReinforceHandle;
	FVector LastGymPackAnchor = FVector(-360.f, 2605.f, 75.f);
	bool bGymNextSpawnIsTroll = true;
	static const FName GymGoblinSquadId;
};
