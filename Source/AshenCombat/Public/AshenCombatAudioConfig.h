// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/NetSerialization.h"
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
 * Wire format of FAshenImpactCue for UAshenCombatComponent::MulticastPlayCombatImpactFX (Unreliable).
 * ~30 bytes: 1 cm-quantized location, 16-bit unit normals, the shared RandomSeed (variant pick / decal yaw / pitch jitter),
 * the sound event enum, one flag byte and 1-byte quantized damage / intensity. Round-trip is covered by
 * AshenCombat.Net.CoopAuthorityAndReplicationContract.
 */
USTRUCT()
struct ASHENCOMBAT_API FAshenImpactCueNet
{
	GENERATED_BODY()

	static constexpr uint8 FlagHeavy        = 1 << 0;
	static constexpr uint8 FlagGuardBreak   = 1 << 1;
	static constexpr uint8 FlagPostureBreak = 1 << 2;
	static constexpr uint8 FlagParry        = 1 << 3;
	static constexpr uint8 FlagBlocked      = 1 << 4;
	static constexpr uint8 FlagLethal       = 1 << 5;

	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantizeNormal SprayDirection = FVector::ForwardVector;

	UPROPERTY()
	FVector_NetQuantizeNormal SparkNormal = FVector::BackwardVector;

	UPROPERTY()
	int32 RandomSeed = 1337;

	UPROPERTY()
	uint8 SoundEvent = 0;

	UPROPERTY()
	uint8 Flags = 0;

	/** IntensityScale * 100, clamped to [0, 255]. */
	UPROPERTY()
	uint8 IntensityQ = 100;

	/** DamageAmount, clamped to [0, 255]. */
	UPROPERTY()
	uint8 DamageQ = 20;

	static FAshenImpactCueNet FromCue(const FAshenImpactCue& Cue)
	{
		FAshenImpactCueNet Net;
		Net.Location = FVector_NetQuantize(Cue.Location);
		Net.SprayDirection = FVector_NetQuantizeNormal(Cue.SprayDirection.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));
		Net.SparkNormal = FVector_NetQuantizeNormal(Cue.SparkNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::BackwardVector));
		Net.RandomSeed = Cue.RandomSeed;
		Net.SoundEvent = static_cast<uint8>(Cue.SoundEvent);
		Net.Flags = static_cast<uint8>((Cue.bIsHeavy ? FlagHeavy : 0) | (Cue.bIsGuardBreak ? FlagGuardBreak : 0) | (Cue.bIsPostureBreak ? FlagPostureBreak : 0)
			| (Cue.bIsParry ? FlagParry : 0) | (Cue.bIsBlocked ? FlagBlocked : 0) | (Cue.bIsLethal ? FlagLethal : 0));
		Net.IntensityQ = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Cue.IntensityScale * 100.f), 0, 255));
		Net.DamageQ = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Cue.DamageAmount), 0, 255));
		return Net;
	}

	FAshenImpactCue ToCue() const
	{
		FAshenImpactCue Cue;
		Cue.SoundEvent = static_cast<EAshenCombatSoundEvent>(SoundEvent);
		Cue.Location = Location;
		Cue.SprayDirection = SprayDirection;
		Cue.SparkNormal = SparkNormal;
		Cue.RandomSeed = RandomSeed;
		Cue.bIsHeavy = (Flags & FlagHeavy) != 0;
		Cue.bIsGuardBreak = (Flags & FlagGuardBreak) != 0;
		Cue.bIsPostureBreak = (Flags & FlagPostureBreak) != 0;
		Cue.bIsParry = (Flags & FlagParry) != 0;
		Cue.bIsBlocked = (Flags & FlagBlocked) != 0;
		Cue.bIsLethal = (Flags & FlagLethal) != 0;
		Cue.IntensityScale = static_cast<float>(IntensityQ) / 100.f;
		Cue.DamageAmount = static_cast<float>(DamageQ);
		return Cue;
	}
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
