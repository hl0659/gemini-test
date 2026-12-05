// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenShrineActor.generated.h"

class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenWorldPointMode : uint8
{
	CampBedroll      UMETA(DisplayName = "Camp Bedroll"),
	CrystalThreshold UMETA(DisplayName = "Crystal Threshold"),
	SoulFragment     UMETA(DisplayName = "Fragmented Soul"),
	ShortcutGate     UMETA(DisplayName = "One-Way Shortcut Gate"),
	ClassSoulShard   UMETA(DisplayName = "Rival Class Soul-Shard")
};

/**
 * Interactive dungeon world-point actor supporting Stage 1 World Bible prototypes:
 * - CampBedroll: Physical dungeon-entrance camp where the player sleeps, restores vitals/cooldowns, and swaps skill loadouts.
 * - CrystalThreshold: Earned Boss Vault "Underway" shortcut linking to a fresh seeded dungeon once the Boss falls.
 * - SoulFragment: Glowing fragmented soul left at the player's death site; reclaiming it grants an accelerated stat-recovery buff.
 */
UCLASS()
class ASHENWORLD_API AAshenShrineActor : public AActor
{
	GENERATED_BODY()

public:
	AAshenShrineActor();

	virtual void Tick(float DeltaTime) override;

	/** Configures visual layout, lighting, collision, and range for Camp, Crystal Threshold, or Soul Fragment. */
	void ConfigurePointMode(EAshenWorldPointMode InMode, bool bInitiallyActivated = true);

	/** Toggles Crystal Threshold active state (dormant while Boss Vault is active, luminous cyan-violet once conquered). */
	void SetThresholdActivated(bool bNewActivated);

	/** True when the given actor is within interaction / reclaim range. */
	bool IsActorInInteractRange(const AActor* Actor) const;

	/** For ShortcutGate: true when Actor is standing on the Unlock (+X / deep loop) side of the gate. */
	bool IsActorOnUnlockSide(const AActor* Actor) const;

	/** For ShortcutGate: raises the barred iron portcullis & disables blocking collision permanently. */
	bool UnlockShortcutGate();

	EAshenWorldPointMode GetPointMode() const { return PointMode; }
	bool IsThresholdActivated() const { return bThresholdActivated; }
	float GetInteractRadiusCm() const { return InteractRadiusCm; }

	/** Stage 2 Pillar 3: Class Soul-Shard metadata dropped by slain Rival Climbers for [X] Multi-Class Relic absorption. */
	void ConfigureClassSoulShard(FName InClassShardId, const FString& InClassDisplayName);
	FName GetClassShardId() const { return ClassShardId; }
	const FString& GetClassShardDisplayName() const { return ClassShardDisplayName; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WorldPoint")
	TObjectPtr<USceneComponent> ShrineRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WorldPoint")
	TObjectPtr<UStaticMeshComponent> PedestalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WorldPoint")
	TObjectPtr<UStaticMeshComponent> FlameCrystalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WorldPoint")
	TObjectPtr<UPointLightComponent> ShrineLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldPoint")
	EAshenWorldPointMode PointMode = EAshenWorldPointMode::CampBedroll;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldPoint")
	bool bThresholdActivated = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WorldPoint")
	float InteractRadiusCm = 360.f;

	float BaseLightIntensity = 20000.f;
	float BaseCrystalZ = 78.f;
	float HoverTime = 0.f;

	FName ClassShardId = NAME_None;
	FString ClassShardDisplayName;
};
