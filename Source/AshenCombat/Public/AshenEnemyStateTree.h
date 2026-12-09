// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "StateTreeConditionBase.h"
#include "StateTreeEvaluatorBase.h"
#include "StateTreeTaskBase.h"
#include "Tasks/StateTreeAITask.h"
#include "WeaponDataAsset.h"
#include "AshenEnemyStateTree.generated.h"

class AAshenAIController;
class UAshenEnemyArchetype;
struct FAshenArchetypeAttack;

/*
 * C++ StateTree nodes for /Game/Data/AI/ST_Ashen_HumanoidCombat (built by UAshenEnemyAIBuilder).
 * Nodes resolve their AAshenAIController via Context.GetOwner() (UStateTreeAIComponent's owner) and share the
 * per-agent FAshenAICombatContext on it, so the compiled asset needs no editor property bindings.
 *
 * Tree layout (Root, TrySelectChildrenInOrder; every child transitions OnStateCompleted -> Root):
 *   Incapacitated (IsIncapacitated)       -> StaggeredWait
 *   FleeOrRegroup (ShouldFleeOrRegroup)   -> FleeOrRegroup (disarmed / morale-break flee / regroup rally)
 *   FeralRoar     (ShouldFeralRoar)       -> FeralRoar (brief <=0.85s pack detect / chase-rally roar)
 *   ReactiveGuard (ShouldGuard)           -> ReactiveGuard
 *   RangedCast    (IsRangedCaster)        -> RangedCast
 *   MeleeAttack   (CanMeleeAttack)        -> MeleeAttack
 *   MoveToSlot                            -> MoveToSlot (yields every 0.15 s or as soon as a higher state is selectable)
 */

/** Empty instance data struct required by UE 5.9 StateTree compiler for stateless evaluators/conditions/tasks. */
USTRUCT()
struct ASHENCOMBAT_API FAshenST_EmptyInstanceData
{
	GENERATED_BODY()
};

/** Global evaluator: Director registration/slot lease, target, geometry, windup perception, temperament, squad events. */
USTRUCT(meta = (DisplayName = "Ashen Combat Context", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_CombatContextEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void TreeStop(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

// --- Conditions -------------------------------------------------------------------------------------------------

USTRUCT(meta = (DisplayName = "Ashen Is Incapacitated", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_IsIncapacitated : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Ashen Should Flee Or Regroup", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_ShouldFleeOrRegroup : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Ashen Should Feral Roar", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_ShouldFeralRoar : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Ashen Should Guard", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_ShouldGuard : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Ashen Is Ranged Caster With Target", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_IsRangedCaster : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Ashen Can Melee Attack", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenSTC_CanMeleeAttack : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

// --- Tasks ------------------------------------------------------------------------------------------------------

/** Holds while Staggered / KnockedDown / Dead; releases any held Director token immediately. */
USTRUCT(meta = (DisplayName = "Ashen Staggered Wait", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_StaggeredWait : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_EmptyInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_FeralRoarInstanceData
{
	GENERATED_BODY()
	UPROPERTY() float RemainingSec = 0.80f;
	UPROPERTY() float StartHealth = 0.f;
};

/** Brief (<=0.85s) feral pack detection / chase-rally roar; stops ONLY this goblin and interrupts on damage. */
USTRUCT(meta = (DisplayName = "Ashen Feral Roar", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_FeralRoar : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_FeralRoarInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_FleeOrRegroupInstanceData
{
	GENERATED_BODY()
	UPROPERTY() float YieldTimer = 0.20f;
};

/** Handles morale-broken fleeing (clamped inside room/arena home bounds), disarmed panic flee, and regroup rally pullback. */
USTRUCT(meta = (DisplayName = "Ashen Flee Or Regroup", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_FleeOrRegroup : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_FleeOrRegroupInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_MoveToSlotInstanceData
{
	GENERATED_BODY()
	UPROPERTY() float YieldTimer = 0.f;
};

/** Detour Crowd / NavMesh move to the Director ring slot (Front/Flank/Ranged/Wait) with facing + strafing; peels on RushedBackliner. */
USTRUCT(meta = (DisplayName = "Ashen Move To Slot", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_MoveToSlot : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_MoveToSlotInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_MeleeAttackInstanceData
{
	GENERATED_BODY()
	UPROPERTY() EAshenAttackVector CurrentVector = EAshenAttackVector::None;
	UPROPERTY() int32 RemainingComboHits = 0;
	UPROPERTY() bool bFeintPlanned = false;
	UPROPERTY() float FeintFollowupTimer = 0.f;
	UPROPERTY() float Elapsed = 0.f;
	UPROPERTY() uint8 LastPhase = 0; // EAshenCombatPhase
};

/**
 * Director-token-gated melee attack: picks a vector by distance + temperament (Thrust root-motion lunge as gap-closer),
 * optional combo chain / readable feint / combo-breaker, and off-screen tell (+OffScreenExtraWindupSec + whoosh).
 * GUARANTEE: the token is released at Recovery and in ExitState (stagger/cancel/death), so tokens never leak.
 */
USTRUCT(meta = (DisplayName = "Ashen Melee Attack", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_MeleeAttack : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_MeleeAttackInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_ReactiveGuardInstanceData
{
	GENERATED_BODY()
	UPROPERTY() float HoldRemaining = 0.f;
};

/** Raises StartBlock() after the human reaction delay when the target winds up in front; counters after a blocked hit. */
USTRUCT(meta = (DisplayName = "Ashen Reactive Guard", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_ReactiveGuard : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_ReactiveGuardInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenST_RangedCastInstanceData
{
	GENERATED_BODY()
	UPROPERTY() bool bCasting = false;
	UPROPERTY() float YieldTimer = 0.f;
	UPROPERTY() float CastElapsed = 0.f;
	UPROPERTY() bool bHasVantageGoal = false;
	UPROPERTY() FVector VantageGoal = FVector::ZeroVector;
	UPROPERTY() float VantageRefreshTimer = 0.f;
};

/** Fireball Mage: Special token -> StartEmberCast at Ranged distance; retreats toward a Frontliner and publishes RushedBackliner when rushed. */
USTRUCT(meta = (DisplayName = "Ashen Ranged Cast", Category = "Ashen|AI"))
struct ASHENCOMBAT_API FAshenST_RangedCast : public FStateTreeAIActionTaskBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAshenST_RangedCastInstanceData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** Shared, StateTree-independent brain predicates (used by conditions, MoveToSlot yield checks, and tests). */
namespace AshenAIBrain
{
	ASHENCOMBAT_API bool IsIncapacitated(const AAshenAIController* AI);
	ASHENCOMBAT_API bool ShouldFleeOrRegroup(const AAshenAIController* AI);
	ASHENCOMBAT_API bool ShouldFeralRoar(const AAshenAIController* AI);
	ASHENCOMBAT_API bool ShouldGuard(const AAshenAIController* AI);
	ASHENCOMBAT_API bool IsRangedCasterWithTarget(const AAshenAIController* AI);
	ASHENCOMBAT_API bool CanMeleeAttack(const AAshenAIController* AI);
	ASHENCOMBAT_API EAshenAttackVector AttackTagToVector(const FGameplayTag& Tag);

	/**
	 * Pure 2D spell friendly-fire geometry check: returns false if any living ally stands inside SplashRadiusCm
	 * around TargetLoc or within CorridorRadiusCm of the CasterLoc -> TargetLoc projectile line segment.
	 */
	ASHENCOMBAT_API bool IsSpellLaneClearOfAllies(
		const FVector& CasterLoc,
		const FVector& TargetLoc,
		const TArray<FVector>& AllyLocations,
		float CorridorRadiusCm,
		float SplashRadiusCm);

	/**
	 * Picks the highest-weight ranged spell on Arch valid at DistanceCm whose sightline & friendly-fire constraints
	 * pass (when Arch->bRespectsFriendlyFire is true). OutBlockedByAlly is set if at least one in-range spell was
	 * skipped due to an ally in its corridor or splash zone (triggers active sightline-seeking).
	 */
	ASHENCOMBAT_API const FAshenArchetypeAttack* PickClearRangedSpell(
		const UAshenEnemyArchetype* Arch,
		float DistanceCm,
		bool bHasLineOfSight,
		const FVector& CasterLoc,
		const FVector& TargetLoc,
		const TArray<FVector>& LivingAllyLocations,
		bool& OutBlockedByAlly);
}
