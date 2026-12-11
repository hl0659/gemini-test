// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "AshenEnemyArchetype.h"
#include "AshenLootTypes.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenLootCategory : uint8
{
	Coin        UMETA(DisplayName = "Coin"),
	MonsterCore UMETA(DisplayName = "Monster Core"),
	Crystal     UMETA(DisplayName = "Crystal"),
	Weapon      UMETA(DisplayName = "Weapon"),
	Armor       UMETA(DisplayName = "Armor"),
	Trophy      UMETA(DisplayName = "Trophy"),
	Material    UMETA(DisplayName = "Material"),
	Consumable  UMETA(DisplayName = "Consumable")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenLootItem
{
	GENERATED_BODY()

	/** Unique per-corpse entry ID for atomic co-op looting (prevents stale-index item shifts). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	int32 EntryId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	FName ItemId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	EAshenLootCategory Category = EAshenLootCategory::Material;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	int32 Quantity = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	int32 ValueCoin = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	TSoftObjectPtr<UStaticMesh> WorldMesh;

	bool IsQuickLootCurrency() const
	{
		return Category == EAshenLootCategory::Coin
			|| Category == EAshenLootCategory::MonsterCore
			|| Category == EAshenLootCategory::Crystal;
	}
};

/** Single weighted/chance roll entry inside a UAshenLootTableDataAsset. */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenLootTableEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	FName ItemId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	EAshenLootCategory Category = EAshenLootCategory::Material;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
	int32 MinQuantity = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
	int32 MaxQuantity = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0"))
	int32 ValueCoin = 1;

	/** Probability [0..1] that this entry rolls onto the corpse (1.0 = guaranteed). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DropChance = 1.0f;
};

/**
 * Sole data-driven source of truth for enemy corpse loot rolls (AGENTS.md Rule 7).
 * Authored on disk under /Game/Data/AI/DA_LootTable_* by UAshenEnemyAIBuilder and registered in AssetManagerSettings.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenLootTableDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	TArray<FAshenLootTableEntry> Entries;

	bool Validate(FString& OutError) const;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	static const TCHAR* GoblinFloor1Path;
	static const TCHAR* RivalClimberPath;
	static const TCHAR* Floor1BeastPath;
	static const TCHAR* HighlandTrollPath;

	static const TCHAR* GetDefaultPathForRole(EAshenEnemyRole Role);
	static UAshenLootTableDataAsset* LoadDefaultForRole(EAshenEnemyRole Role);
};

DECLARE_MULTICAST_DELEGATE(FAshenLootChangedEvent);

/**
 * Physical world pickup for an enemy's IN-HAND weapon ONLY (per Hayden 2026-12-08: only in-hand gear drops physically;
 * all other items stay on the body for Skyrim-style corpse looting). Replicated & bounded FIFO world cap.
 */
UCLASS()
class ASHENCOMBAT_API AAshenDroppedWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxWorldDroppedWeapons = 16;

	AAshenDroppedWeaponPickup();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static AAshenDroppedWeaponPickup* SpawnDroppedWeapon(
		UWorld* World,
		UStaticMesh* WeaponMesh,
		const FName& InWeaponId,
		const FText& InDisplayName,
		int32 InValueCoin,
		const FTransform& SocketWorldTransform,
		const FVector& LinearVelocity,
		const FVector& HitImpulse);

	UFUNCTION(BlueprintPure, Category = "Loot")
	FText GetWeaponDisplayName() const { return WeaponDisplayName; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	FName GetWeaponId() const { return WeaponId; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	int32 GetValueCoin() const { return ValueCoin; }

	FAshenLootItem MakeLootItem() const;
	UStaticMeshComponent* GetPickupMeshComp() const { return PickupMeshComp; }

protected:
	UFUNCTION()
	void OnRep_WeaponMeshAsset();

	static void EnforceWorldDropCap(UWorld* World);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UStaticMeshComponent> PickupMeshComp;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponMeshAsset)
	TObjectPtr<UStaticMesh> ReplicatedWeaponMesh;

	UPROPERTY(Replicated)
	FName WeaponId = NAME_None;

	UPROPERTY(Replicated)
	FText WeaponDisplayName;

	UPROPERTY(Replicated)
	int32 ValueCoin = 8;
};

/**
 * Replicated Skyrim-style corpse loot container attached to enemies.
 * Holds physical/scavenged items (coins, monster cores, crystals, trophies, non-hand gear — never Ash Shards).
 * Shared first-come-first-served in co-op with atomic server-authoritative removal.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenLootComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenLootComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Deterministic seeded loot roll from an explicit on-disk UAshenLootTableDataAsset (sole source of truth). */
	void PopulateFromLootTable(const UAshenLootTableDataAsset* Table, int32 Seed);

	/** Deterministic seeded loot roll resolving the default on-disk UAshenLootTableDataAsset for Role (fail-loud if missing). */
	void PopulateForEnemyRole(EAshenEnemyRole Role, int32 Seed);

	/** Atomic server-authoritative take of a single item by stable EntryId. Returns false if already taken by another player. */
	bool TakeItemByEntryId(int32 EntryId, FAshenLootItem& OutTaken);

	/** Atomic server-authoritative take of all remaining items on the corpse. */
	int32 TakeAll(TArray<FAshenLootItem>& OutTaken);

	/** Atomic server-authoritative [Z] quick-loot of Coins, Monster Cores, and Crystals only. */
	int32 TakeCurrenciesOnly(TArray<FAshenLootItem>& OutTaken);

	/** Atomic server-authoritative extraction of Monster Cores only (auto-collected on enemy kill). */
	int32 TakeMonsterCoresOnly(TArray<FAshenLootItem>& OutTaken);

	/** Clears all remaining items on the corpse (server-authoritative). */
	void ClearAllLoot();

	/** Adds a single item directly (server-authoritative; used for deterministic test setup / special drops). */
	void AddLootItemDirect(const FAshenLootItem& Item);

	const TArray<FAshenLootItem>& GetLootItems() const { return LootItems; }
	bool HasAnyLoot() const { return LootItems.Num() > 0; }
	bool IsLootPopulated() const { return bLootPopulated; }
	bool HasQuickLootCurrencies() const;

	FAshenLootChangedEvent OnLootChanged;

protected:
	UFUNCTION()
	void OnRep_LootItems();

	UPROPERTY(ReplicatedUsing = OnRep_LootItems)
	TArray<FAshenLootItem> LootItems;

	UPROPERTY(Replicated)
	bool bLootPopulated = false;

	int32 NextEntryId = 1;
};

/**
 * Lightweight replicated player inventory holding looted coins, cores, crystals, trophies, and picked-up weapons.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void AddLootItem(const FAshenLootItem& Item);
	void AddLootItems(const TArray<FAshenLootItem>& InItems);

	int32 GetCoins() const { return Coins; }
	int32 GetMonsterCores() const { return MonsterCores; }
	int32 GetCrystals() const { return Crystals; }
	const TArray<FAshenLootItem>& GetItems() const { return Items; }
	int32 GetTotalItemCount() const;
	FString FormatPickupSummary(const TArray<FAshenLootItem>& Taken) const;

protected:
	UPROPERTY(Replicated)
	int32 Coins = 0;

	UPROPERTY(Replicated)
	int32 MonsterCores = 0;

	UPROPERTY(Replicated)
	int32 Crystals = 0;

	UPROPERTY(Replicated)
	TArray<FAshenLootItem> Items;
};
