// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AshenCombatComponent.h"
#include "AshenAnimNotifies.generated.h"

class UAnimMontage;

/**
 * Authored combat phase timing windows extracted from a montage's UAshenANS_AttackPhaseWindow notifies.
 * Single source of truth for enemy attack phase durations: UAshenCombatComponent remains the authoritative
 * server clock, while montage notify windows author Windup / Active / Recovery boundaries.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenMontagePhaseTimings
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	bool bValid = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float WindupStartSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float WindupEndSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float ActiveStartSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float ActiveEndSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float RecoveryStartSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float RecoveryEndSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float TotalLengthSec = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	bool bHasMotionWarpWindup = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Timing")
	float MotionWarpEndSec = 0.f;

	float GetWindupDuration() const { return FMath::Max(0.f, WindupEndSec - WindupStartSec); }
	float GetActiveDuration() const { return FMath::Max(0.f, ActiveEndSec - ActiveStartSec); }
	float GetRecoveryDuration() const { return FMath::Max(0.f, RecoveryEndSec - RecoveryStartSec); }
};

/**
 * Authoring AnimNotifyState marking Windup, Active, and Recovery windows directly on enemy attack UAnimMontages.
 * Phase transitions are still ticked authoritatively by UAshenCombatComponent (NullRHI/dedicated-server safe);
 * ExtractMontagePhaseTimings() reads these windows at load time so animation and combat phases stay locked within <= 1 frame.
 */
UCLASS(meta = (DisplayName = "Ashen Attack Phase Window"))
class ASHENCOMBAT_API UAshenANS_AttackPhaseWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
	EAshenCombatPhase Phase = EAshenCombatPhase::Active;

	virtual FString GetNotifyName_Implementation() const override;

	/**
	 * Extracts authored Windup / Active / Recovery windows (and MotionWarping presence) from Montage->Notifies.
	 * Fails closed (returns false, OutTimings.bValid=false) if required Windup or Active windows are missing or invalid.
	 */
	static bool ExtractMontagePhaseTimings(const UAnimMontage* Montage, FAshenMontagePhaseTimings& OutTimings);

	/**
	 * Computes exact montage PlayRate so an authored segment of length AuthoredSegmentSec spans TargetDurationSec.
	 * Clamped safely to [0.25, 3.0] to prevent degenerate zero/infinite rates.
	 */
	static float ComputeSyncedPlayRate(float AuthoredSegmentSec, float TargetDurationSec, const TCHAR* Context = nullptr);
};
