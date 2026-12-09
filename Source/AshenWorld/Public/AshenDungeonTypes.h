// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenEnemyCharacter.h"
#include "AshenDungeonTypes.generated.h"

UENUM(BlueprintType)
enum class EAshenRoomArchetype : uint8
{
	ShrineHub        UMETA(DisplayName = "Camp Entrance"),
	Corridor         UMETA(DisplayName = "Corridor"),
	Stairwell        UMETA(DisplayName = "Stairwell"),
	CombatChamber    UMETA(DisplayName = "Combat Chamber"),
	BossVault        UMETA(DisplayName = "Boss Vault"),
	VerticalAtrium   UMETA(DisplayName = "Vertical Atrium (2-Story)"),
	ShortcutCorridor UMETA(DisplayName = "Shortcut Passage")
};

/**
 * Remnant-2-style hand-crafted micro-vignettes slotted deterministically into procedural rooms.
 */
UENUM(BlueprintType)
enum class EAshenRoomInjectable : uint8
{
	None                 UMETA(DisplayName = "None"),
	FallenClimberCamp    UMETA(DisplayName = "Fallen Climber Camp"),
	RivalClimberAmbush   UMETA(DisplayName = "Rival Climber Ambush"),
	AncientCrucibleRelic UMETA(DisplayName = "Ancient Monolith Shard"),
	QuietBreathPool      UMETA(DisplayName = "Quiet Cistern Pool")
};

UENUM(BlueprintType)
enum class EAshenCardinalWall : uint8
{
	North, // +X (Yaw 0)
	East,  // +Y (Yaw 90)
	South, // -X (Yaw 180)
	West   // -Y (Yaw 270)
};

USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenDoorSocketDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EAshenCardinalWall Wall = EAshenCardinalWall::North;

	/** Local floor-center position of the doorway opening on this room's outer boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector LocalPosition = FVector::ZeroVector;

	/** Local outward facing yaw in degrees (0=+X, 90=+Y, 180=-X, 270=-Y). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float LocalOutwardYaw = 0.f;
};

USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenRoomArchetypeSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EAshenRoomArchetype Archetype = EAshenRoomArchetype::Corridor;

	/** Outer footprint (X length, Y width, Z ceiling height above entry floor). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector Dimensions = FVector(900.f, 460.f, 380.f);

	/** Lowest local floor Z (e.g. -200 for descending Stairwell, 0 for flat rooms). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float MinFloorZ = 0.f;

	/** Standardized doorway opening dimensions (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DoorWidth = 280.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DoorHeight = 320.f;

	/** Doorway sockets; index 0 is always the South (-X) entry socket (except ShrineHub which only exits North). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<FAshenDoorSocketDef> Sockets;
};

USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenEncounterSpawnSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EAshenEnemyRole Role = EAshenEnemyRole::RivalSwordsman;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector LocalOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float LocalYaw = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 DifficultyTier = 0;

	/** Optional explicit UAshenEnemyArchetype object path override (empty = default archetype for Role). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FString ArchetypePath;
};

USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenPlacedRoomNode
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	int32 RoomIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly)
	int32 ParentRoomIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly)
	int32 DepthFromShrine = 0;

	UPROPERTY(BlueprintReadOnly)
	bool bIsSideBranch = false;

	UPROPERTY(BlueprintReadOnly)
	EAshenRoomArchetype Archetype = EAshenRoomArchetype::Corridor;

	UPROPERTY(BlueprintReadOnly)
	FString RoomLabel;

	UPROPERTY(BlueprintReadOnly)
	FTransform WorldTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly)
	FBox WorldBounds = FBox(ForceInit);

	/** Indices into the archetype's Sockets array that are connected to a neighbor room. */
	UPROPERTY(BlueprintReadOnly)
	TArray<int32> ConnectedSocketIndices;

	/** Planned encounter enemies for this room. */
	UPROPERTY(BlueprintReadOnly)
	TArray<FAshenEncounterSpawnSpec> EncounterSpawns;

	/** Bonus Ash Shards / legacy clear value when all enemies in this room are defeated. */
	UPROPERTY(BlueprintReadOnly)
	int32 RoomClearShardBonus = 0;

	/** Optional hand-crafted injectable storytelling vignette slotted into this room. */
	UPROPERTY(BlueprintReadOnly)
	EAshenRoomInjectable InjectableVignette = EAshenRoomInjectable::None;

	/** True when this room is a quiet zero-enemy pacing Breath chamber. */
	UPROPERTY(BlueprintReadOnly)
	bool bIsQuietBreathRoom = false;
};

USTRUCT(BlueprintType)
struct ASHENWORLD_API FAshenDungeonLayout
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	int32 Seed = 1337;

	UPROPERTY(BlueprintReadOnly)
	TArray<FAshenPlacedRoomNode> Rooms;

	UPROPERTY(BlueprintReadOnly)
	int32 ShrineRoomIndex = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 BossRoomIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly)
	int32 TotalEncounterRooms = 0;

	/** Number of algorithmic Jaquays loop back-edges connecting separate branches into a real cycle. */
	UPROPERTY(BlueprintReadOnly)
	int32 LoopBackEdgeCount = 0;

	/** World transform of the one-way barred iron Shortcut Gate (Forward +X points toward the Unlock/Deep side). */
	UPROPERTY(BlueprintReadOnly)
	bool bHasShortcutGate = false;

	UPROPERTY(BlueprintReadOnly)
	FTransform ShortcutGateTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly)
	bool bValid = false;
};
