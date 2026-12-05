// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AshenHUD.generated.h"

class UAshenSkillComponent;
struct FAshenSkillSlotHUDState;

/**
 * Clean, diegetic dark-fantasy Combat Gauntlet HUD displaying:
 * - Minimalist Vermintide flow reticle + Timed Parry / Heavy Charge / Skill Charge feedback
 * - Health, Stamina, Mana, and Posture pools
 * - 4-Slot GAS Active Skill Bar (Q / E Main, R Subclass, F Combo) with live cooldowns
 * - Compact combat controls legend & projected enemy status bars
 */
UCLASS()
class ASHENCOMBAT_API AAshenHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& FillColor, const FString& Label);
	void DrawSkillSlotCard(float X, float Y, float W, float H, const FAshenSkillSlotHUDState& SlotState);
};
