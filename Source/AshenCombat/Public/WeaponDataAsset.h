// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponDataAsset.generated.h"

class UAnimSequence;
class UStaticMesh;

UENUM(BlueprintType)
enum class EAshenAttackVector : uint8
{
	None       UMETA(DisplayName = "None"),
	SlashLeft  UMETA(DisplayName = "Slash Left"),
	SlashRight UMETA(DisplayName = "Slash Right"),
	Thrust     UMETA(DisplayName = "Thrust"),
	Overhead   UMETA(DisplayName = "Overhead"),
	Kick       UMETA(DisplayName = "Kick")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenAttackProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float WindupTime = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float ActiveTime = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float RecoveryTime = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost")
	float StaminaCost = 18.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float BaseDamage = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float PostureDamage = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float HitstopSeconds = 0.055f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float ReachCm = 155.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float SweepRadiusCm = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy")
	float HeavyDamageMultiplier = 1.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy")
	float HeavyPostureMultiplier = 1.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float ForwardLungeImpulse = 160.f;
};

/**
 * Per-weapon combat cadence, reach, posture, and viewmodel mesh DataAsset.
 * Defaults are tuned for the Knight's Oakeshott XVIIIb Longsword + Heater Shield.
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UWeaponDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UWeaponDataAsset();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText WeaponDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UStaticMesh> WeaponMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UStaticMesh> OffhandShieldMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	bool bHasOffhandShield = true;

	// --- First-Person Skeletal Animations (played on SKM_FP_KnightArms) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimSlashLeft;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimSlashRight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimThrust;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimOverhead;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimBlock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimParrySnap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile SlashLeftProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile SlashRightProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile ThrustProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile OverheadProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile KickProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defense")
	float BaseParryWindowSeconds = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defense")
	float BlockStaminaPerDamage = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float HeavyHoldThresholdSeconds = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float FeintStaminaRefundRatio = 0.5f;

	const FAshenAttackProfile& GetAttackProfile(EAshenAttackVector Vector) const;
};
