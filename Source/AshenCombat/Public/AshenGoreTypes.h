// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "AshenGoreTypes.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenGoreEffect : uint8
{
	InstantKill         UMETA(DisplayName = "Instant Kill (Head)"),
	DropWeaponAndDisarm UMETA(DisplayName = "Drop Weapon & Disarm (Weapon Arm)"),
	BleedStagger        UMETA(DisplayName = "Bleed & Stagger (Off Arm)"),
	DownedBleedOut      UMETA(DisplayName = "Downed Bleed-Out (Leg)")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenGoreZoneConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	FName ZoneId = NAME_None;

	/** Bone hidden via HideBoneByName(..., PBO_Term) when this zone is severed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	FName HideBone = NAME_None;

	/** Parent bone that stays intact and carries the bloody stump cap. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	FName ParentBone = NAME_None;

	/** Explicit hit bone names mapping to this dismemberment zone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	TArray<FName> HitBones;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	TSoftObjectPtr<UStaticMesh> StumpMesh;

	/** Exact stump transform in ParentBone local space (computed directly in UE 5.9 by tools/ue5_import_goblin_gore.py). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	FTransform StumpLocalTransform = FTransform::Identity;

	/** Rigid severed limb mesh (used for single-segment zones like Head, LowerArm, Calf). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	TSoftObjectPtr<UStaticMesh> RigidGibMesh;

	/** Exact rigid gib transform in HideBone local space (computed directly in UE 5.9). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	FTransform RigidGibLocalTransform = FTransform::Identity;

	/** Articulated severed limb mesh on the creature skeleton (used for elbow/knee multi-segment zones). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	TSoftObjectPtr<USkeletalMesh> SkinnedGibMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore")
	EAshenGoreEffect GameplayEffect = EAshenGoreEffect::BleedStagger;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore", meta = (ClampMin = "0.0"))
	float BleedDps = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore", meta = (ClampMin = "0.0"))
	float SeverImpulse = 280.0f;
};

/** Compact replicated event describing the latest sever impulse so all co-op clients launch identical cosmetic gibs. */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenSeveredImpulseEvent
{
	GENERATED_BODY()

	UPROPERTY()
	int8 ZoneIndex = INDEX_NONE;

	UPROPERTY()
	FVector_NetQuantize ImpactPoint = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantizeNormal ImpulseDir = FVector::ForwardVector;

	UPROPERTY()
	int32 RandomSeed = 1337;

	UPROPERTY()
	uint8 SequenceCounter = 0;
};

/**
 * Reusable DataAsset defining all severable zones, stump caps, flying gibs, and sever trigger rules
 * for a creature species (e.g., /Game/Data/AI/DA_Gore_Goblin_Floor1).
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenGoreProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static constexpr const TCHAR* GoblinFloor1Path  = TEXT("/Game/Data/AI/DA_Gore_Goblin_Floor1.DA_Gore_Goblin_Floor1");
	static constexpr const TCHAR* HighlandTrollPath = TEXT("/Game/Data/AI/DA_Gore_HighlandTroll.DA_Gore_HighlandTroll");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Rules", meta = (ClampMin = "0.0"))
	float MinStrengthForLiveSever = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Rules", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavyLiveSeverChance = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Rules", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GuardBrokenOrRiposteSeverChance = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Rules", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavyLethalSeverChance = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Rules", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LightLethalSeverChance = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Pool", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxWorldGibs = 20;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Pool", meta = (ClampMin = "5.0"))
	float GibLifetimeSec = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gore|Zones")
	TArray<FAshenGoreZoneConfig> Zones;

	/**
	 * Resolves hit bone strictly to a severable zone index (explicit hit bone ALWAYS wins).
	 * Only if HitBone == NAME_None and bIsOverheadAttack is true does it fall back to Head (and logs a warning).
	 */
	int32 FindZoneIndexForHitBone(FName HitBone, bool bIsOverheadAttack, bool& bOutUsedFallback) const;

	/** Pure deterministic server-side sever roll (seeded for co-op parity & unit tests). */
	bool EvaluateSeverTrigger(
		bool bIsLethal,
		bool bIsHeavy,
		bool bTargetGuardBrokenOrRiposte,
		float AttackerStrength,
		int32 RandomSeed) const;

	bool Validate(FString& OutError) const;

	/** Preloads all stump & gib soft references on enemy spawn to avoid mid-combat synchronous hitches. */
	void PreloadGoreAssets() const;
};

/**
 * Cosmetic per-client physics actor representing a severed limb or head.
 * Supports both rigid StaticMesh gibs (Head, LowerArm, Calf) and pose-matched SkeletalMesh gibs (UpperArm, Thigh),
 * bounded globally by a world FIFO ring buffer and dripping timed floor blood decals while tumbling.
 */
UCLASS()
class ASHENCOMBAT_API AAshenSeveredGibActor : public AActor
{
	GENERATED_BODY()

public:
	AAshenSeveredGibActor();

	static AAshenSeveredGibActor* SpawnRigidGib(
		UWorld* World,
		UStaticMesh* GibMesh,
		const FTransform& WorldTransform,
		const FVector& Impulse,
		int32 RandomSeed,
		int32 MaxWorldGibs,
		float LifetimeSec);

	static AAshenSeveredGibActor* SpawnSkinnedGib(
		UWorld* World,
		USkeletalMesh* GibMesh,
		USkeletalMeshComponent* SourceBodyMesh,
		FName RootImpulseBone,
		const FVector& Impulse,
		int32 RandomSeed,
		int32 MaxWorldGibs,
		float LifetimeSec);

	UStaticMeshComponent* GetRigidMeshComp() const { return RigidMeshComp; }
	USkeletalMeshComponent* GetSkinnedMeshComp() const { return SkinnedMeshComp; }

protected:
	virtual void Tick(float DeltaTime) override;
	static void EnforceWorldGibCap(UWorld* World, int32 MaxWorldGibs);

	UPROPERTY(VisibleAnywhere, Category = "Gore")
	TObjectPtr<UStaticMeshComponent> RigidMeshComp;

	UPROPERTY(VisibleAnywhere, Category = "Gore")
	TObjectPtr<USkeletalMeshComponent> SkinnedMeshComp;

	int32 RemainingBloodDrips = 3;
	float DripTimer = 0.22f;
	int32 DripSeed = 1337;
	FName TrackedBoneName = NAME_None;
};
