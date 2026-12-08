// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AshenGameMode.generated.h"

/**
 * Base combat GameMode: First-Person AAshenCharacter + AAshenHUD.
 * Spawns no enemies itself; encounters come from map placement or AAshenDungeonGameMode / AAshenTestRoomGameMode.
 * (The legacy 3-Wave Gauntlet was deleted in A2 Branch 2.)
 */
UCLASS()
class ASHENCOMBAT_API AAshenGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAshenGameMode();
};
