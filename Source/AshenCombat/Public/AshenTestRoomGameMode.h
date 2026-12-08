// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenGameMode.h"
#include "AshenTestRoomGameMode.generated.h"

class AAshenCharacter;
enum class EAshenDungeonInputAction : uint8;

/**
 * Clean Combat Test Room GameMode (/Game/Maps/L_CombatTestRoom).
 * Does NOT spawn Gauntlet duelist waves or chase AI on BeginPlay.
 * Pressing [G] resets player vitals and resets all AAshenTrainingDummy stations in the room.
 */
UCLASS()
class ASHENCOMBAT_API AAshenTestRoomGameMode : public AAshenGameMode
{
	GENERATED_BODY()

public:
	AAshenTestRoomGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Resets player vitals and all training dummies in the test room without spawning a Gauntlet duelist. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	void ResetTestRoom();

protected:
	void EnsurePlayerBound();
	void HandleTestRoomInputAction(EAshenDungeonInputAction Action);

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenCharacter> BoundKnight;
};
