// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AshenDuelWaveDataAsset.h"
#include "WeaponDataAsset.h"
#include "AshenAIController.generated.h"

class AAshenCharacter;
class AAshenEnemyCharacter;
class UAshenCombatComponent;
class UStateTreeAIComponent;

UENUM(BlueprintType)
enum class EAshenDuelAIState : uint8
{
	Idle,
	Approach,
	CircleAndSpace,
	Attacking,
	GuardBlock,
	RangedCast,
	RetreatRecover
};

/**
 * Tactical Medieval Swordsman AI Controller for L_CombatGauntlet.
 * Attaches UE 5.8 UStateTreeAIComponent (ready for StateTree asset overrides) and
 * executes a wave-escalating duelist combat brain: spacing, footwork circling,
 * deterministic reactive Block against player windups, multi-hit combos,
 * readable feints, fair parryable tells, and riposte punish windows.
 */
UCLASS()
class ASHENCOMBAT_API AAshenAIController : public AAIController
{
	GENERATED_BODY()

public:
	AAshenAIController();

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaTime) override;

	void ApplyWaveConfig(const FAshenDuelWaveConfig& Config);
	void OnDuelRespawned();
	void SetAISeed(int32 InSeed);
	int32 GetAISeed() const { return AISeed; }
	void SetRequireLineOfSightToAggro(bool bRequireLOS) { bRequireLineOfSightToAggro = bRequireLOS; }
	void AlertAggro(bool bAlertAllies = true);
	void NotifyBlockedPlayerHit();
	bool HasAggroedPlayer() const { return bHasAggroedPlayer; }

	EAshenDuelAIState GetDuelState() const { return DuelState; }
	const FAshenDuelWaveConfig& GetActiveWaveConfig() const { return ActiveWaveConfig; }
	int32 GetRemainingComboHits() const { return RemainingComboHits; }
	bool IsFeinting() const { return bFeintPlannedThisSwing || PendingFeintFollowupTimer > 0.f; }
	bool IsUsingNavMeshPathing() const { return bUsingNavMeshPathing; }
	bool IsBossEnragedPhase() const { return bBossEnragedPhase; }

protected:
	void EnterState(EAshenDuelAIState NewState, float Duration);
	void FaceTargetSmoothly(AActor* Target, float DeltaTime);
	AAshenCharacter* FindTargetKnight() const;
	EAshenAttackVector ChooseNextAttackVector(const AAshenEnemyCharacter* SelfEnemy, EAshenAttackVector ExcludeVector) const;
	bool HasLowObstacleBetween(const AAshenEnemyCharacter* SelfEnemy, const AActor* Target) const;
	FVector ComputeAllyFlankSeparation(const AAshenEnemyCharacter* SelfEnemy, const AAshenCharacter* TargetKnight) const;
	FVector ApplyObstacleAvoidance(const AAshenEnemyCharacter* SelfEnemy, const FVector& DesiredDir) const;
	void BeginPlannedAttack(AAshenEnemyCharacter* SelfEnemy, UAshenCombatComponent* EnemyCombat);
	void HandlePoiseTriggered(AActor* LastAttacker);
	void ReinitializeAIRng();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|StateTree")
	TObjectPtr<UStateTreeAIComponent> StateTreeAIComponent;

	/** Server-owned deterministic seed passed from an encounter/dungeon seed (AI controllers are server-only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Determinism")
	int32 AISeed = 1337;

	FRandomStream AIRng;
	int32 RespawnCount = -1;
	float CircleCloseBiasCm = -8.f;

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

	bool bRequireLineOfSightToAggro = false;
	bool bHasAggroedPlayer = false;
	bool bPendingBlockCounter = false;
	bool bNavMeshUnavailable = false;
	bool bUsingNavMeshPathing = false;
	bool bBossEnragedPhase = false;
	float NavRepathCooldown = 0.f;
	float RangedCastCooldown = 1.1f;

	// A1: reactive defence fires after a human-like delay instead of on the same tick as the player's windup.
	float PendingReactiveBlockTimer = 0.f;
	// A1: set when the combat component's flinch budget is spent; answered with a combo-breaker when free to act.
	bool bPendingComboBreaker = false;
	TWeakObjectPtr<UAshenCombatComponent> PoiseBoundCombat;
	FDelegateHandle PoiseTriggeredHandle;
};
