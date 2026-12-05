// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/PoseSnapshot.h"
#include "AshenAnimInstance.generated.h"

class UAnimSequence;

USTRUCT()
struct ASHENCOMBAT_API FAshenAnimSlotSnapshot
{
	GENERATED_BODY()

	const UAnimSequence* Seq = nullptr;
	float Time = 0.f;
	float Weight = 0.f;
	bool bLoop = false;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenAnimEvalSnapshot
{
	GENERATED_BODY()

	const UAnimSequence* IdleSeq = nullptr;
	float IdleTime = 0.f;

	const UAnimSequence* WalkSeq = nullptr;
	float WalkTime = 0.f;
	float LocomotionBlendAlpha = 0.f;

	TArray<FAshenAnimSlotSnapshot> ActionSlots;

	/** Optional captured ragdoll pose blended smoothly out during knockdown get-up recovery. */
	FPoseSnapshot RecoveryPoseSnapshot;
	float RecoveryBlendAlpha = 0.f;
};

USTRUCT()
struct ASHENCOMBAT_API FAshenAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FAshenAnimInstanceProxy() = default;
	explicit FAshenAnimInstanceProxy(UAnimInstance* InAnimInstance)
		: FAnimInstanceProxy(InAnimInstance)
	{
	}

	virtual bool Evaluate(FPoseContext& Output) override;

	void SetSnapshot(const FAshenAnimEvalSnapshot& InSnapshot) { EvalSnapshot = InSnapshot; }
	const FAshenAnimEvalSnapshot& GetSnapshot() const { return EvalSnapshot; }

private:
	static bool SampleSequencePose(const UAnimSequence* Sequence, float Time, bool bLoop, FAnimationPoseData& OutPoseData);

	FAshenAnimEvalSnapshot EvalSnapshot;
};

/**
 * Pure-C++ UAnimInstance with smooth multi-slot action crossfading (0.08-0.18s),
 * Idle <-> Walk locomotion blending, Heavy Windup apex hold, and bPauseAnims hitstop support.
 */
UCLASS()
class ASHENCOMBAT_API UAshenAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UAshenAnimInstance();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Sets the Idle & Walk locomotion clips and normalized movement speed [0..1]. */
	void SetLocomotionState(UAnimSequence* InIdleAnim, UAnimSequence* InWalkAnim, float InMoveSpeedNorm);

	/** Smoothly blends a combat action clip over any active locomotion/previous action. */
	void PlayCombatAction(UAnimSequence* Sequence, float BlendInSeconds = 0.10f, float BlendOutSeconds = 0.14f, bool bLoop = false, float PlayRate = 1.0f, bool bAutoBlendOut = false);

	/** Smoothly blends all active combat action slots back down to locomotion. */
	void ReturnToLocomotion(float BlendOutSeconds = 0.15f);

	/** Holds the primary action playback cursor at its current time (e.g. Heavy Windup apex). */
	void SetHoldAtApex(bool bHold);

	/** Updates playback rate on the currently active primary action slot. */
	void SetActiveActionPlayRate(float PlayRate);

	/** Returns current playback time (seconds) of the active primary combat action. */
	float GetActiveActionTime() const;

	/** Returns current blend weight [0..1] of the active primary combat action. */
	float GetActiveActionWeight() const;

	/** Returns current playback rate of the active primary combat action. */
	float GetActiveActionPlayRate() const;

	/** Returns current smoothed locomotion Idle <-> Walk blend alpha [0..1]. */
	float GetLocomotionBlendAlpha() const { return MoveSpeedAlpha; }

	/** Returns number of currently live action slots (including blending-out slots). */
	int32 GetActiveSlotCount() const { return ActionSlots.Num(); }

	/** Returns the AnimSequence currently assigned to the active primary combat action slot. */
	UAnimSequence* GetActiveActionSequence() const;

	bool IsHoldingAtApex() const { return bHoldAtApex; }

	/** Captures the current skeletal pose (e.g. settled ragdoll) and blends back into locomotion over BlendSeconds. */
	void CaptureRagdollRecoveryPose(float BlendSeconds = 0.55f);

	/** Returns current ragdoll get-up pose blend weight [0..1]. */
	float GetRagdollRecoveryAlpha() const { return RecoveryBlendAlpha; }

	/** Resets all action slots, locomotion timers, and apex hold cleanly (used on respawn). */
	void ResetAnimState();

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

	void SyncProxySnapshot();

	struct FActionSlotState
	{
		TObjectPtr<UAnimSequence> Sequence = nullptr;
		float Time = 0.f;
		float Weight = 0.f;
		float TargetWeight = 1.f;
		float BlendInDuration = 0.10f;
		float BlendOutDuration = 0.14f;
		float PlayRate = 1.0f;
		bool bLoop = false;
		bool bIsPrimary = true;
		bool bAutoBlendOut = false;
	};

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> WalkAnim;

	/** Keeps all UAnimSequence pointers currently referenced by Proxy snapshot alive from GC. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> KeptAliveActionRefs;

	TArray<FActionSlotState> ActionSlots;

	float IdleTime = 0.f;
	float WalkTime = 0.f;
	float MoveSpeedAlpha = 0.f;
	float TargetMoveSpeedNorm = 0.f;
	bool bHoldAtApex = false;

	FPoseSnapshot SavedRecoveryPose;
	float RecoveryBlendAlpha = 0.f;
	float RecoveryBlendDuration = 0.55f;
};
