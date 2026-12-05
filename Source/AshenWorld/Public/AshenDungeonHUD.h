// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenHUD.h"
#include "AshenDungeonHUD.generated.h"

/**
 * Stage 1 Mini-Dungeon HUD extending AAshenHUD with the Push-or-Extract expedition panel:
 * - Active Seed, Current Room Name, Rooms Cleared & Boss Vault status
 * - Carried (Unbanked / At-Risk) vs. Banked Ash Shards & Expedition Rank
 * - Contextual Safe Shrine prompts ([X] Bank & Rest, [V] Swap Loadout, [N] Reroll Seed)
 */
UCLASS()
class ASHENWORLD_API AAshenDungeonHUD : public AAshenHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
