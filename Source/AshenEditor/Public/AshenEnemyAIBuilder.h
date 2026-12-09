// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenEnemyAIBuilder.generated.h"

/**
 * Deterministic editor builder for A2 Branch 2 enemy AI assets (run via tools/ue5_build_enemy_ai_assets.py):
 * - /Game/Data/AI/DA_Archetype_{Frontliner,Skirmisher,FireballMage,PackSwarmer,HeavyBrute,DungeonMiniBoss}
 *   (UAshenEnemyArchetype; the authored values below are the single source for every enemy's AI + vitals),
 * - /Game/Data/AI/ST_Ashen_HumanoidCombat (UStateTree, UStateTreeAIComponentSchema), compiled fail-closed.
 */
UCLASS()
class ASHENEDITOR_API UAshenEnemyAIBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Builds archetypes + StateTree; returns false (and logs why) if any asset fails to validate, compile, or save. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildEnemyAIAssets();

	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildEnemyArchetypes();

	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildLootTables();

	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildHumanoidCombatStateTree();

	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildSquadBarksDataTable();

	/** Spawns one clean BSP NavMeshBoundsVolume, builds navigation, and verifies every VerifyPoint projects onto NavMesh (fail-closed). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAI")
	static bool BuildAndVerifyNavMesh(UWorld* World, FVector CenterCm, FVector BoxSizeCm, const TArray<FVector>& VerifyPoints);
};
