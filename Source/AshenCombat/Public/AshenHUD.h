// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AshenHUD.generated.h"

/**
 * Clean, diegetic dark-fantasy Combat Gauntlet HUD displaying:
 * - Minimalist directional attack-vector reticle + Timed Parry / Heavy Charge feedback
 * - Health, Stamina, and Posture pools
 * - Compact Knight 4-Vector combat controls legend
 */
UCLASS()
class ASHENCOMBAT_API AAshenHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& FillColor, const FString& Label);
};
