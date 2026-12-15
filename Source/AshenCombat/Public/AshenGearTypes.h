// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "AshenGearTypes.generated.h"

class USkeletalMesh;
class UStaticMesh;

UENUM(BlueprintType)
enum class EAshenGearSlot : uint8
{
	Chest     UMETA(DisplayName = "Chest"),
	Legs      UMETA(DisplayName = "Legs"),
	Feet      UMETA(DisplayName = "Feet"),
	Hands     UMETA(DisplayName = "Hands"),
	Waist     UMETA(DisplayName = "Waist / Belt"),
	Shoulders UMETA(DisplayName = "Shoulders"),
	Cloak     UMETA(DisplayName = "Back / Cloak"),
	Helm      UMETA(DisplayName = "Helm")
};

/**
 * Data-driven modular armor row for DT_AshenGear (/Game/Data/DT_AshenGear).
 * Drives BOTH UE 5.9 Mutable graph generation (AshenMutableBuilder) and runtime
 * equipment / loot drops (UAshenEquipmentComponent) with ZERO hardcoded item paths!
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenGearTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gear")
	EAshenGearSlot Slot = EAshenGearSlot::Chest;

	/** Mutable ObjectGroup name (e.g. "Chest", "Legs", "Feet", "Hands", "Waist", "Shoulders"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	FString MutableGroupName;

	/** Mutable option name within the group (e.g. "Meshy_Gambeson", "Starter_Belt"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	FString MutableOptionName;

	/** Conformed Master-Mannequin SkeletalMesh on SK_Ashen_MetaHuman. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	TSoftObjectPtr<USkeletalMesh> EquippedMesh;

	/** Optional world-drop / inventory ground StaticMesh (Phase 2D loot/drops). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> WorldDropMesh;

	/** Reusable standardized anatomical body-mask ClipHull StaticMesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	TSoftObjectPtr<UStaticMesh> ClipHullMesh;

	/** Section tags exposed by this piece (e.g. "LowerLegs", "ChestSleeves"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	TArray<FString> OwnMutableTags;

	/** Target tags clipped by ClipHullMesh (e.g. "BaseSkin", "LowerLegs"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	TArray<FString> ClipTargetTags;

	/** Normalized shoulder/torso bulk [0..1] for UAshenAnimInstance clearance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gear")
	float ShoulderBulk = 0.0f;

	/** Whether this piece is the Mutable group default option. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	bool bDefaultOption = false;

	/** True on full-enclosed helms/masks that should hide the separate MetaHuman head mesh to guarantee zero face clipping. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutable")
	bool bHideBaseHead = false;
};
