// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AshenCombatAudioConfig.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundClass;
class USoundConcurrency;
class USoundMix;

/** Logical combat sound categories routed through UAshenAudioSubsystem (zero raw hardcoded PlaySound paths). */
UENUM(BlueprintType)
enum class EAshenCombatSoundEvent : uint8
{
	SwingLight    UMETA(DisplayName = "Swing Light"),
	SwingHeavy    UMETA(DisplayName = "Swing Heavy"),
	HitFlesh      UMETA(DisplayName = "Hit Flesh"),
	HitFleshHeavy UMETA(DisplayName = "Hit Flesh Heavy"),
	HitArmor      UMETA(DisplayName = "Hit Armor"),
	HitWood       UMETA(DisplayName = "Hit Wood"),
	HitStone      UMETA(DisplayName = "Hit Stone"),
	ParryRing     UMETA(DisplayName = "Parry Ring"),
	BlockThud     UMETA(DisplayName = "Block Thud"),
	GuardPush     UMETA(DisplayName = "Guard Push"),
	PostureBreak  UMETA(DisplayName = "Posture Break"),
	WeaponInspect UMETA(DisplayName = "Weapon Inspect"),
	IdleFidget    UMETA(DisplayName = "Idle Fidget"),
	KickWhoosh    UMETA(DisplayName = "Kick Whoosh"),
	DodgeWhoosh   UMETA(DisplayName = "Dodge Whoosh"),
	PropShatter   UMETA(DisplayName = "Prop Shatter")
};

/**
 * Replicable / multicast-ready cosmetic combat impact payload shared by UAshenAudioSubsystem and UAshenCombatVFXSubsystem.
 * All client-side randomness (variant pick, decal yaw, pitch jitter) derives from RandomSeed (AGENTS.md rule 11).
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenImpactCue
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	EAshenCombatSoundEvent SoundEvent = EAshenCombatSoundEvent::HitFlesh;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	FVector Location = FVector::ZeroVector;

	/** Direction blood/debris sprays OUTWARD from the impact along the blade swing (away from struck body). */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	FVector SprayDirection = FVector::ForwardVector;

	/** Direction sparks/deflection kick back toward the incoming weapon / off the armor surface. */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	FVector SparkNormal = FVector::BackwardVector;

	/** Replicable seed so all co-op clients see matching cosmetic decal/pitch variations. */
	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	int32 RandomSeed = 1337;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsHeavy = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsGuardBreak = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsPostureBreak = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsParry = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsBlocked = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	bool bIsLethal = false;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	float DamageAmount = 20.f;

	UPROPERTY(BlueprintReadWrite, Category = "Combat|Cue")
	float IntensityScale = 1.0f;
};

/**
 * Project-wide combat audio routing, mix, attenuation, concurrency, and default Fab SoundCue registry.
 * Stored on disk as /Game/Data/Audio/DA_CombatAudioConfig (registered in AssetManager for cooking).
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UAshenCombatAudioConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundMix> DefaultSoundMix;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundClass> MasterSoundClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundClass> CombatSoundClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundClass> FoleySoundClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundClass> AmbienceSoundClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mix")
	TSoftObjectPtr<USoundClass> UISoundClass;

	/** Spatial attenuation with NonSpatializedRadiusStart (~150 cm) so owner 1P swings sound centered while 3P/enemies spatialize. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routing")
	TSoftObjectPtr<USoundAttenuation> CombatAttenuation3D;

	/** Per-owner concurrency cap (MaxCount=2, bLimitToOwner=true) preventing rapid swing overlap without cutting other fighters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routing")
	TSoftObjectPtr<USoundConcurrency> SwingConcurrency;

	/** Global combat impact concurrency cap (MaxCount=6, stop oldest) supporting 4+ target VT2 cleaves without dropping hits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routing")
	TSoftObjectPtr<USoundConcurrency> ImpactConcurrency;

	/** Default curated Fab SoundCues by combat event (used when a weapon does not supply a per-weapon override). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds")
	TMap<EAshenCombatSoundEvent, TSoftObjectPtr<USoundBase>> DefaultEventSounds;

	/** Validates that all configured Mix/Routing/Sound soft references resolve to valid assets. */
	bool ValidateAssetReferences(TArray<FString>& OutErrors) const;
};
