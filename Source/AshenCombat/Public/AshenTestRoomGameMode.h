// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenGameMode.h"
#include "AshenTestRoomGameMode.generated.h"

class AAshenCharacter;
enum class EAshenDungeonInputAction : uint8;

/**
 * Clean Combat Test Room GameMode (/Game/Maps/L_CombatTestRoom).
 * Spawns no enemies on BeginPlay (stations are placed by tools/ue5_build_combat_test_room.py).
 * Pressing [G] resets player vitals and resets all AAshenTrainingDummy stations in the room.
 */
UCLASS()
class ASHENCOMBAT_API AAshenTestRoomGameMode : public AAshenGameMode
{
	GENERATED_BODY()

public:
	AAshenTestRoomGameMode();

	virtual void BeginPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Resets all players' vitals and all training dummies in the test room. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	void ResetTestRoom();

protected:
	void BindPlayerCharacter(AAshenCharacter* Knight);
	void HandleTestRoomInputAction(EAshenDungeonInputAction Action);

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenCharacter>> BoundKnights;
};
