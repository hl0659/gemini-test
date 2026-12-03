// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AshenDuelWaveDataAsset.h"
#include "WeaponDataAsset.h"
#include "AshenAIController.generated.h"

class AAshenCharacter;
class AAshenEnemyCharacter;
class UStateTreeAIComponent;

UENUM(BlueprintType)
enum class EAshenDuelAIState : uint8
{
	Idle,
	Approach,
	CircleAndSpace,
	Attacking,
	GuardBlock,
	RetreatRecover
};

/**
 * Tactical Medieval Swordsman AI Controller for L_CombatGauntlet.
 * Attaches UE 5.8 UStateTreeAIComponent (ready for StateTree asset overrides) and
 * executes a wave-escalating duelist combat brain: spacing, footwork circling,
 * deterministic reactive Shield Block against player windups, multi-hit combos,
 * readable feints, fair parryable tells, and riposte punish windows.
 */
UCLASS()
class ASHENCOMBAT_API AAshenAIController : public AAIController
{
	GENERATED_BODY()

public:
	AAshenAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaTime) override;

	void ApplyWaveConfig(const FAshenDuelWaveConfig& Config);
	void OnDuelRespawned();

	EAshenDuelAIState GetDuelState() const { return DuelState; }
	const FAshenDuelWaveConfig& GetActiveWaveConfig() const { return ActiveWaveConfig; }
	int32 GetRemainingComboHits() const { return RemainingComboHits; }
	bool IsFeinting() const { return bFeintPlannedThisSwing || PendingFeintFollowupTimer > 0.f; }

protected:
	void EnterState(EAshenDuelAIState NewState, float Duration);
	void FaceTargetSmoothly(AActor* Target, float DeltaTime);
	AAshenCharacter* FindTargetKnight() const;
	EAshenAttackVector ChooseNextAttackVector(EAshenAttackVector ExcludeVector) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|StateTree")
	TObjectPtr<UStateTreeAIComponent> StateTreeAIComponent;

	FAshenDuelWaveConfig ActiveWaveConfig;
	bool bHasWaveConfig = false;

	EAshenDuelAIState DuelState = EAshenDuelAIState::Idle;
	float StateTimer = 0.f;
	float AttackCooldown = 0.8f;
	float StrafeSign = 1.f;
	int32 AttackPatternIndex = 0;

	int32 RemainingComboHits = 0;
	bool bFeintPlannedThisSwing = false;
	bool bFeintedLastSwing = false;
	float PendingFeintFollowupTimer = 0.f;
	EAshenAttackVector LastAttackVector = EAshenAttackVector::None;
	bool bEvaluatedPlayerWindup = false;

	UPROPERTY(EditAnywhere, Category = "AI|Combat")
	float AggroRadiusCm = 1450.f;

	UPROPERTY(EditAnywhere, Category = "AI|Combat")
	float IdealDuelRangeCm = 175.f;

	UPROPERTY(EditAnywhere, Category = "AI|Combat")
	float MaxAttackRangeCm = 205.f;
};
