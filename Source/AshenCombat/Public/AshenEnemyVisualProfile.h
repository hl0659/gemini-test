// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatComponent.h"
#include "Engine/DataAsset.h"
#include "AshenEnemyVisualProfile.generated.h"

class UAnimInstance;
class UAnimMontage;
class UAshenGoreProfile;
class UMaterialInterface;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;

/** Additional animation montage variants for one EAshenAttackVector (adds visible swing variety across a pack). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenAttackMontageVariantList
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TArray<TSoftObjectPtr<UAnimMontage>> Variants;
};

/**
 * Data-driven visual, rig, weapon-attachment, and montage contract for non-MetaHuman modern-AnimBP
 * enemy families (e.g. Floor 1 Nocturnal Goblin; reusable for Troll/Hound/Boss upgrades in A4).
 * Owned by UAshenEnemyArchetype::VisualProfile so AAshenEnemyCharacter never hardcodes per-creature paths
 * or falls through to Rival Knight assets (AGENTS.md Rules 6 & 7).
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenEnemyVisualProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// --- Skeleton & AnimBlueprint ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<USkeletalMesh> SkeletalMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftClassPtr<UAnimInstance> AnimBlueprintClass;

	/** Optional material override applied across all skeletal mesh slots (e.g. ritual war-paint variant on Goblin Shaman). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UMaterialInterface> MaterialOverride;

	// --- Capsule & Mesh Placement ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "15.0"))
	float CapsuleRadiusCm = 32.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "30.0"))
	float CapsuleHalfHeightCm = 72.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement")
	float MeshZOffsetCm = -72.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement")
	float MeshYawDeg = -90.f;

	/** Authored natural walk clip ground speed (cm/s) used to scale locomotion stride rate without foot sliding. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "50.0"))
	float NaturalWalkSpeedCmS = 185.f;

	// --- Attached Physical Weapon (also used for Branch 2 physical in-hand drops) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TSoftObjectPtr<UStaticMesh> PrimaryWeaponMesh;

	/** Optional alternate in-hand weapons for pack silhouette variety (e.g. Goblin Shiv alongside Cleaver). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TArray<TSoftObjectPtr<UStaticMesh>> AlternateWeaponMeshes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FName WeaponSocketName = TEXT("weapon_r_socket");

	/** Optional reusable live dismemberment & gore profile (e.g., /Game/Data/AI/DA_Gore_Goblin_Floor1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gore")
	TSoftObjectPtr<UAshenGoreProfile> GoreProfile;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "20.0"))
	float WeaponBladeLengthCm = 44.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "60.0"))
	float WeaponReachCm = 140.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "10.0"))
	float WeaponSweepRadiusCm = 24.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1.0"))
	float BaseLightDamage = 16.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1.0"))
	float BaseHeavyDamage = 26.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1.0"))
	float BasePostureDamage = 18.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.20"))
	float MinReadableWindupSec = 0.42f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	bool bUsesRootMotionMontages = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	bool bHasMetalArmor = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	bool bHasMetalHelm = false;

	// --- Attack Montages (per EAshenAttackVector) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TMap<EAshenAttackVector, TSoftObjectPtr<UAnimMontage>> AttackMontages;

	/** Optional extra attack montages per vector so packs visibly vary their 1H slashes & leaps. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TMap<EAshenAttackVector, FAshenAttackMontageVariantList> AdditionalAttackMontages;

	// --- Reaction & Utility Montages ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageHitFront;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageHitBack;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageHitLeft;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageHitRight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageParry;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageGroggyStart;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageShout;

	/** Optional ranged spell cast montage (e.g. AM_Goblin_CastFireball on Goblin Shaman). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageCastSpell;

	/** Optional pack-buff rally chant montage (e.g. AM_Goblin_ShamanRally on Goblin Shaman). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montages")
	TSoftObjectPtr<UAnimMontage> MontageRally;

	/** True when this visual profile carries an ember-tipped staff (attaches PyroCastLight & muzzle to WeaponMeshComp +Z). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Caster")
	bool bHasStaffTipEmberLight = false;

	/** Local +Z offset along WeaponMeshComp where the staff's glowing cinder crystal sits (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Caster", meta = (ClampMin = "10.0"))
	float StaffTipOffsetCm = 86.5f;

	/** Total duration of a ranged spell cast on this profile (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Caster", meta = (ClampMin = "0.4"))
	float CastDurationSec = 1.30f;

	/** Elapsed time into the cast when the projectile launches from the staff tip (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Caster", meta = (ClampMin = "0.15"))
	float CastReleaseTimeSec = 0.68f;

	// --- Species-specific Feral Vocal & Heavy Brute Impact Cues (routed via UAshenAudioSubsystem 3D attenuation) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> FeralRoarSFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float FeralRoarPitchMin = 1.28f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float FeralRoarPitchMax = 1.48f;

	/** Optional heavy windup vocal/grunt cue (e.g. Highland Troll deep roar on Overhead/heavy swings). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> AttackWindupSFX;

	/** Optional heavy ground-slam / shockwave impact cue (e.g. Highland Troll maul earth-slam). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> HeavyImpactSFX;

	// --- Heavy Brute Overhead Ground-Slam Shockwave (server-authoritative AoE + replicated VFX/shake) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam")
	bool bOverheadGroundSlamShockwave = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "30.0"))
	float GroundSlamForwardOffsetCm = 145.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "60.0"))
	float GroundSlamRadiusCm = 245.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "0.0"))
	float GroundSlamDamage = 18.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "0.0"))
	float GroundSlamPostureDamage = 42.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "100.0"))
	float GroundSlamShakeRadiusCm = 900.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|GroundSlam", meta = (EditCondition = "bOverheadGroundSlamShockwave", ClampMin = "0.0", ClampMax = "8.0"))
	float GroundSlamShakeIntensityDeg = 3.2f;

	bool Validate(FString& OutError) const;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	static const TCHAR* GoblinFloor1Path;
	static const TCHAR* GoblinShamanPath;
	static const TCHAR* HighlandTrollPath;
};
