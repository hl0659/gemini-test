// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCharacter.h"
#include "AshenGameMode.h"
#include "AshenDungeonGameMode.generated.h"

class AAshenDungeonBuilder;
class AAshenEnemyCharacter;

UENUM(BlueprintType)
enum class EAshenExpeditionState : uint8
{
	Exploring,
	PlayerSlainRespawning,
	BossConquered
};

/**
 * Stage 1 Mini-Dungeon GameMode aligned with docs/WORLD_BIBLE.md:
 * - Physical Camp Bedroll at the dungeon entrance (Sleep/Rest + Swap Skill Loadout — no fast-travel shrines)
 * - Zero gear decay; Death = "Wake Where You Last Slept" with temporary physical stat loss
 *   and a reclaimable Fragmented Soul left at your death spot (grants 2x accelerated stat recovery buff)
 * - Invisibly tracks TotalDeathCount across iterations (groundwork for Floor 100 / canon NG+ reveal)
 * - Earned Boss Vault Crystal Threshold ("Underway" transit to a fresh seeded dungeon once conquered)
 */
UCLASS()
class ASHENWORLD_API AAshenDungeonGameMode : public AAshenGameMode
{
	GENERATED_BODY()

public:
	AAshenDungeonGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Starts/rebuilds the dungeon on the specified Seed and places the player at the Camp Entrance. */
	void StartExpeditionWithSeed(int32 NewSeed, bool bUnusedLegacyFlag = false);

	/** [X] Contextual world interaction: Step through Awakened Crystal Threshold, reclaim Soul Fragment, or Rest at Camp. */
	bool InteractWithShrine();

	/** [V] Hot-swaps between Stage 1 Skill Loadout Presets at the Camp Bedroll rest point. */
	bool CycleShrineLoadoutPreset();

	/** [N] Rerolls a deterministic new dungeon seed at Camp or the Awakened Boss Vault Crystal Threshold. */
	bool RerollDungeonSeed();

	/** [G] Quiet Stage 1 debug unstuck fallback back to Camp Entrance. */
	void QuickReturnToShrine();

	/**
	 * Review hub spawner (allow-listed in DefaultGame.ini): puts the player on flat open floor in front of a same-floor
	 * pack of at least MinGoblins goblins: every living enemy (any room) 10 m or more away, the nearest pack goblin
	 * 15 m or nearer, at least half the pack in sight, a full nav path to it, facing the pack. A fixed grid search, so
	 * a seed always gives the same start. Returns false (station problem, logged as an error) when no point qualifies.
	 */
	UFUNCTION()
	bool ReviewStartAtGoblinRoom(int32 MinGoblins);

	/** Reclaims the dropped Fragmented Soul if present and within range (also auto-triggered on walk-over). */
	bool TryReclaimSoulFragment(bool bIgnoreRange = false);

	/** Stage 2 Pillar 3: Absorbs a slain Rival Climber's Class Soul-Shard into the Multi-Class Relic ([X]). */
	bool TryAbsorbNearbyClassSoulShard(bool bIgnoreRange = false);
	bool HasAbsorbedClassShard(FName ClassShardId) const { return AbsorbedClassShards.Contains(ClassShardId); }
	const TArray<FName>& GetAbsorbedClassShards() const { return AbsorbedClassShards; }
	bool IsPlayerNearClassSoulShard() const { return NearbyClassSoulShard.IsValid(); }
	FString GetNearbyClassSoulShardLabel() const;

	// --- Const Queries (HUD & Automation Tests) ---
	AAshenDungeonBuilder* GetDungeonBuilder() const { return DungeonBuilder.Get(); }
	EAshenExpeditionState GetExpeditionState() const { return ExpeditionState; }
	int32 GetActiveSeed() const { return ActiveSeed; }
	int32 GetTotalDeathCount() const { return TotalDeathCount; }
	int32 GetTemporaryPhysicalStatPenalty() const { return TemporaryPhysicalStatPenalty; }
	bool HasActiveSoulFragment() const { return bHasActiveSoulFragment; }
	bool IsSoulRecoveryBuffActive() const { return SoulRecoveryBuffRemaining > 0.f; }
	float GetSoulRecoveryBuffRemaining() const { return SoulRecoveryBuffRemaining; }
	int32 GetDeedMilestoneRank() const { return DeedMilestoneRank; }
	int32 GetActiveLoadoutPresetIndex() const { return ActiveLoadoutPresetIndex; }
	FString GetActiveLoadoutPresetName() const;
	FString GetCurrentRoomLabel() const { return CurrentRoomLabel; }
	bool IsPlayerNearShrine() const { return bPlayerNearShrine; }
	bool IsPlayerNearCrystalThreshold() const { return bPlayerNearCrystalThreshold; }
	bool IsCrystalThresholdActivated() const;
	bool IsPlayerNearShortcutGate() const { return bPlayerNearShortcutGate; }
	bool IsPlayerOnShortcutUnlockSide() const { return bPlayerOnShortcutUnlockSide; }
	bool IsShortcutGateUnlocked() const;
	const FString& GetStatusBannerTitle() const { return StatusBannerTitle; }
	const FString& GetStatusBannerSubtitle() const { return StatusBannerSubtitle; }
	float GetStatusBannerRemaining() const { return StatusBannerTimer; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dungeon")
	int32 DefaultDungeonSeed = 1337;

protected:
	void EnsurePlayerBound();
	void PlacePlayerAtShrine();
	void HandleDungeonInputAction(EAshenDungeonInputAction Action);
	void HandleDungeonEnemySlain(AAshenEnemyCharacter* Enemy, int32 ShardReward);
	void HandleDungeonRoomCleared(int32 RoomIndex, const FString& RoomLabel, int32 BonusShards, bool bIsBossVault);
	void HandlePlayerSlain();
	void RefreshKnightAttributes(AAshenCharacter* Knight);
	void ShowStatusBanner(const FString& Title, const FString& Subtitle, float Duration = 3.2f);

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenDungeonBuilder> DungeonBuilder;

	UPROPERTY(Transient)
	TWeakObjectPtr<AAshenCharacter> BoundKnight;

	EAshenExpeditionState ExpeditionState = EAshenExpeditionState::Exploring;
	int32 ActiveSeed = 1337;

	/** Silently tracked cumulative deaths across iterations (Floor 100 / NG+ payoff). */
	int32 TotalDeathCount = 0;

	/** Temporary physical stat rollback loss incurred on death (0..4), recovered through combat deeds. */
	int32 TemporaryPhysicalStatPenalty = 0;
	int32 StatRecoveryProgress = 0;
	bool bHasActiveSoulFragment = false;
	FVector LastDeathLocation = FVector::ZeroVector;
	float SoulRecoveryBuffRemaining = 0.f;

	/** Permanent Stage 1 deed-driven growth milestones (earned via room clears & Boss Vault victories). */
	int32 TotalRoomsClearedSession = 0;
	int32 TotalBossesDefeatedSession = 0;
	int32 DeedMilestoneRank = 0;

	int32 ActiveLoadoutPresetIndex = 0;
	bool bPlayerNearShrine = true;
	bool bPlayerNearCrystalThreshold = false;
	bool bPlayerNearShortcutGate = false;
	bool bPlayerOnShortcutUnlockSide = false;
	FString CurrentRoomLabel = TEXT("CAMP ENTRANCE");

	/** Stage 2 Pillar 3: Lethal Class Soul-Shards claimed from slain Rival Climbers (Multi-Class Relic). */
	TArray<FName> AbsorbedClassShards;
	UPROPERTY(Transient)
	TWeakObjectPtr<class AAshenShrineActor> NearbyClassSoulShard;

	float RespawnTimer = 0.f;
	float StatusBannerTimer = 0.f;
	FString StatusBannerTitle;
	FString StatusBannerSubtitle;
};
