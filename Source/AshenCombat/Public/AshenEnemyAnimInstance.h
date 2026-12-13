// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyAnimInstance.generated.h"

class UAnimMontage;

/**
 * Native UE 5.9 AnimInstance parent for enemy / Rival Climber AnimBlueprints (ABP_Ashen_Enemy3P).
 * Unlike UAshenAnimInstance (which uses custom proxy evaluation for the 1P player), this class leaves
 * AnimGraph evaluation completely native so UE5 BlendSpaces, DefaultSlot AnimMontages, CMC Root Motion,
 * and UMotionWarpingComponent operate natively and replicate cleanly in co-op.
 */
UCLASS()
class ASHENCOMBAT_API UAshenEnemyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Horizontal ground speed (cm/s) driving 2D combat locomotion BlendSpace Y axis. */
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Locomotion")
	float GroundSpeed = 0.f;

	/** Actor-local movement heading in degrees [-180, 180] driving 2D locomotion BlendSpace X axis (0=Fwd, +90=Right, -90=Left). */
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Locomotion")
	float DirectionDeg = 0.f;

	/** Dynamic upper-body weapon-ready blend weight (high at idle/prowl, fades down during sprint/stagger so running arms never fight idle). */
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Locomotion")
	float UpperReadyWeight = 0.78f;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Locomotion")
	bool bIsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Combat")
	bool bIsBlocking = false;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Combat")
	bool bIsPostureBroken = false;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Combat")
	bool bIsDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Combat")
	EAshenCombatPhase CombatPhase = EAshenCombatPhase::Idle;

	/** Plays an enemy AnimMontage on DefaultSlot at the given PlayRate & StartTime. Returns true if started. */
	bool PlayEnemyMontage(UAnimMontage* Montage, float PlayRate = 1.f, float StartTime = 0.f);

	/** Plays an enemy AnimMontage with explicit blend-in duration & optional Inertialization blend mode. */
	bool PlayEnemyMontageWithBlend(UAnimMontage* Montage, float PlayRate = 1.f, float StartTime = 0.f, float BlendInSeconds = 0.12f, bool bUseInertialization = false);

	/** Updates PlayRate on an active montage (used to keep Windup / Active / Recovery locked to UAshenCombatComponent). */
	void SetEnemyMontagePlayRate(const UAnimMontage* Montage, float PlayRate);

	/** Repositions an active montage cursor cleanly (used on simulated proxies or after Chill/hitstop drift). */
	void SetEnemyMontagePosition(const UAnimMontage* Montage, float PositionSeconds);

	/** Blends out any active montage on DefaultSlot. */
	void StopEnemyMontages(float BlendOutSeconds = 0.14f);

	/** Returns current montage cursor position in seconds (-1 if not playing). */
	float GetEnemyMontagePosition(const UAnimMontage* Montage) const;

private:
	bool bHasSmoothedLocomotion = false;
	float PrevActorYawDeg = 0.f;
	bool bHasPrevActorYaw = false;
};
