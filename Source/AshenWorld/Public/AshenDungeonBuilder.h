// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenDungeonTypes.h"
#include "AshenDungeonBuilder.generated.h"

class AAshenDungeonRoom;
class AAshenEnemyCharacter;
class AAshenShrineActor;

DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenDungeonEnemySlainEvent, AAshenEnemyCharacter* /*Enemy*/, int32 /*ShardReward*/);
DECLARE_MULTICAST_DELEGATE_FourParams(FAshenDungeonRoomClearedEvent, int32 /*RoomIndex*/, const FString& /*RoomLabel*/, int32 /*ClearBonusShards*/, bool /*bIsBossVault*/);

/**
 * Runtime Modular Dungeon Builder (AshenWorld v1).
 * Solves a deterministic FAshenDungeonLayout from Seed, spawns modular AAshenDungeonRoom actors,
 * places the AAshenShrineActor in the Safe ShrineHub, populates enemy roles per room,
 * and tracks room-clear progression and Boss Vault victory.
 */
UCLASS()
class ASHENWORLD_API AAshenDungeonBuilder : public AActor
{
	GENERATED_BODY()

public:
	AAshenDungeonBuilder();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Clears any existing dungeon actors and builds a fresh deterministic dungeon from Seed. */
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	bool BuildDungeon(int32 Seed);

	/** Destroys all spawned rooms, enemies, and shrine actor cleanly. */
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	void ClearDungeon();

	/** Returns the world transform of the first placed room matching Archetype (used by QA visual camera tours). */
	UFUNCTION(BlueprintCallable, Category = "Dungeon")
	FTransform GetRoomTransformByArchetype(EAshenRoomArchetype Archetype) const;

	/** Respawns enemies in uncleared rooms (used when the player falls and wakes back at Camp). */
	void ResetAliveEnemiesToPosts();

	/** Spawns or moves the player's reclaimable Fragmented Soul marker at the death location. */
	AAshenShrineActor* SpawnSoulFragmentAt(const FVector& WorldLocation);

	/** Removes the active Fragmented Soul marker once reclaimed or reset. */
	void ClearSoulFragment();

	/** Stage 2 Pillar 3: Spawns a Rival Climber's absorbable Class Soul-Shard at their death location. */
	AAshenShrineActor* SpawnClassSoulShardAt(const FVector& WorldLocation, FName ClassShardId, const FString& ClassDisplayName);

	/** Removes a claimed Class Soul-Shard after the player absorbs it with [X]. */
	void RemoveClassSoulShard(AAshenShrineActor* ShardActor);

	const TArray<TWeakObjectPtr<AAshenShrineActor>>& GetActiveClassSoulShards() const { return ActiveClassSoulShards; }

	// --- Queries ---
	const FAshenDungeonLayout& GetLayout() const { return ActiveLayout; }
	int32 GetActiveSeed() const { return ActiveLayout.Seed; }
	int32 GetRoomCount() const { return SpawnedRooms.Num(); }
	const TArray<TWeakObjectPtr<AAshenDungeonRoom>>& GetSpawnedRooms() const { return SpawnedRooms; }
	int32 GetClearedEncounterRoomCount() const { return ClearedEncounterRooms; }
	int32 GetTotalEncounterRoomCount() const { return ActiveLayout.TotalEncounterRooms; }
	bool IsBossDefeated() const { return bBossDefeated; }
	AAshenShrineActor* GetShrineActor() const { return ShrineActor.Get(); }
	AAshenShrineActor* GetCrystalThresholdActor() const { return CrystalThresholdActor.Get(); }
	AAshenShrineActor* GetSoulFragmentActor() const { return SoulFragmentActor.Get(); }
	AAshenShrineActor* GetShortcutGateActor() const { return ShortcutGateActor.Get(); }
	FTransform GetShrinePlayerSpawnTransform() const;
	FString GetRoomLabelAtLocation(const FVector& WorldLocation) const;
	const TArray<TWeakObjectPtr<AAshenEnemyCharacter>>& GetSpawnedEnemies() const { return SpawnedEnemies; }
	int32 GetAliveEnemyCount() const;
	/** Registers an externally spawned enemy (e.g. Rival ambush / tests) with the dungeon's defeat & Class Soul-Shard pipeline. */
	void RegisterExternalEnemyForDefeatTracking(AAshenEnemyCharacter* Enemy);

	FAshenDungeonEnemySlainEvent OnDungeonEnemySlain;
	FAshenDungeonRoomClearedEvent OnDungeonRoomCleared;

protected:
	void HandleEnemyDefeated(AAshenEnemyCharacter* DefeatedEnemy);
	void HandleSquadReinforcementsRequested(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed);
	void HandleSquadFleeStarted(FName SquadId, const FVector& ThreatLocation);
	void RouteSquadToRefugeRoom(FName SquadId, bool bAllowExitFallback);
	FName MakeRoomSquadId(int32 RoomIndex) const;

	FAshenDungeonLayout ActiveLayout;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenDungeonRoom>> SpawnedRooms;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenEnemyCharacter>> SpawnedEnemies;

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenShrineActor> ShrineActor;

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenShrineActor> CrystalThresholdActor;

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenShrineActor> SoulFragmentActor;

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenShrineActor> ShortcutGateActor;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenShrineActor>> ActiveClassSoulShards;

	TMap<int32, int32> RemainingEnemiesPerRoom;
	TMap<FName, int32> SquadIdToRoomIndex;
	FDelegateHandle ReinforceDelegateHandle;
	FDelegateHandle FleeDelegateHandle;
	int32 ClearedEncounterRooms = 0;
	bool bBossDefeated = false;
};
