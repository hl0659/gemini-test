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
 * Creature vocals and footsteps as data (UAshenEnemyAudioComponent plays them). Every list is a random pick with no immediate
 * repeat. Empty list = that sound is off for this creature. Missing assets log an error (Rule 6), never a silent fallback.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenCreatureSoundSet
{
	GENERATED_BODY()

	/** Bark at swing start (combat phase Active). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals")
	TArray<TSoftObjectPtr<USoundBase>> AttackVocals;

	/** Hiss at the attack telegraph (combat phase Windup, incl. pre-lunge gap-closers). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals")
	TArray<TSoftObjectPtr<USoundBase>> WindupVocals;

	/** On taking damage (server decides, per-creature HurtCooldownSec plus a pack-wide HurtPackGapSec). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals")
	TArray<TSoftObjectPtr<USoundBase>> HurtVocals;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals")
	TArray<TSoftObjectPtr<USoundBase>> DeathVocals;

	/** Low chatter on a slow random timer while moving out of an attack (chasing, circling), limited pack-wide by ChatterPackGapSec. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals")
	TArray<TSoftObjectPtr<USoundBase>> ChatterVocals;

	/** Armor/gear rattle on movement and windup. Empty = silent (no warning). Pack-limited by GearRattlePackGapSec. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps")
	TArray<TSoftObjectPtr<USoundBase>> GearRattle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float GearRattleVolume = 0.32f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0"))
	float GearRattlePackGapSec = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0"))
	float GearRattleFalloffCm = 1000.f;

	/** One step per StrideCm travelled on the ground (speed-based stride fallback: the locomotion clips carry no footstep notifies yet). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps")
	TArray<TSoftObjectPtr<USoundBase>> Footsteps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "20.0"))
	float StrideCm = 70.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float FootstepVolume = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float VocalVolume = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float VocalPitchMin = 0.95f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float VocalPitchMax = 1.07f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0"))
	float HurtCooldownSec = 0.9f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0"))
	float HurtPackGapSec = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.5"))
	float ChatterIntervalMinSec = 3.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.5"))
	float ChatterIntervalMaxSec = 7.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0"))
	float ChatterPackGapSec = 1.6f;

	/** Pack-wide gap shared by Windup, Attack and Chatter vocals (0 = off): one creature voice at a time across the pack. Hurt/Death are exempt. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0"))
	float PackVocalGapSec = 0.f;

	/** Chance (0..1) a swing's Attack bark plays, decided from the replicated swing index so every machine agrees. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AttackVocalChance = 1.f;

	/** Chance (0..1) a swing's Windup hiss plays. When it plays, the same swing's Attack bark is skipped (one vocal per swing). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindupVocalChance = 1.f;

	/** Vocal attenuation falloff distance (cm); > 0 replaces CombatAttenuation3D's falloff for this creature's vocals (tighter roll-off). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Vocals", meta = (ClampMin = "0.0"))
	float VocalFalloffCm = 0.f;

	/** Pack-wide minimum gap between any two creature footsteps (0 = off), so a pack's steps don't clatter. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio|Footsteps", meta = (ClampMin = "0.0"))
	float StepPackGapSec = 0.f;

	bool IsEmpty() const
	{
		return AttackVocals.IsEmpty() && WindupVocals.IsEmpty() && HurtVocals.IsEmpty() && DeathVocals.IsEmpty()
			&& ChatterVocals.IsEmpty() && Footsteps.IsEmpty();
	}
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

	// --- Optional Head / Crown Silhouette Accessory (e.g. Goblin Shaman ritual skull headdress; placement owned solely by socket_contract.json) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals|Accessory")
	TSoftObjectPtr<UStaticMesh> HeadAccessoryMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals|Accessory")
	FName HeadAccessorySocketName = TEXT("head_accessory_socket");

	// --- Capsule & Mesh Placement ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "15.0"))
	float CapsuleRadiusCm = 32.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "30.0"))
	float CapsuleHalfHeightCm = 72.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement")
	float MeshZOffsetCm = -72.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Placement")
	float MeshYawDeg = -90.f;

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

	// --- Species-specific Feral Vocal Cue (routed via UAshenAudioSubsystem 3D attenuation) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> FeralRoarSFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float FeralRoarPitchMin = 1.28f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float FeralRoarPitchMax = 1.48f;

	/** Gain of the FeralRoarSFX cue. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float FeralRoarVolume = 0.92f;

	/** Vocals (attack, windup, hurt, death, chatter) and footsteps for this creature family. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Audio")
	FAshenCreatureSoundSet CreatureSounds;

	bool Validate(FString& OutError) const;
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	static const TCHAR* GoblinFloor1Path;
	static const TCHAR* GoblinShamanPath;
};
