// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenEnemyAnimBuilder.generated.h"

/**
 * Deterministic editor builder for A2 Enemy 3P Animation Foundation assets on SK_Ashen_MetaHuman:
 * - /Game/Art/Animations/Enemy3P/BS_Enemy3P_CombatLocomotion (2D Directional Walk/Run BlendSpace)
 * - /Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_* (14 DefaultSlot AnimMontages with authored
 *   UAshenANS_AttackPhaseWindow & Windup-only UAnimNotifyState_MotionWarping notifies)
 * - /Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P (compiled AnimBlueprint parented to UAshenEnemyAnimInstance)
 */
UCLASS()
class ASHENEDITOR_API UAshenEnemyAnimBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildEnemy3PAnimFoundation();

	/** Bakes a smooth Hermite-cubic +Y forward root-motion lunge strictly during [StartSec..EndSec] (holding flat after EndSec so Active/Recovery have 0 overrun). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BakeWindupRootMotionLunge(class UAnimSequence* Sequence, float StartSec, float EndSec, float ForwardDistCm);
};
