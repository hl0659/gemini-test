// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/PoseSnapshot.h"
#include "AshenAnimInstance.generated.h"

class UAnimSequence;

UENUM(BlueprintType)
enum class EAshenHandPose : uint8
{
	None        UMETA(DisplayName = "Animation Driven"),
	RelaxedOpen UMETA(DisplayName = "Relaxed Open"),
	FistClosed  UMETA(DisplayName = "Closed Fist"),
	SwordGrip   UMETA(DisplayName = "Sword Hilt Grip"),
	ShieldGrip  UMETA(DisplayName = "Shield Strap Grip"),
	CastOpen    UMETA(DisplayName = "Spellcast Open"),
	OffhandReady UMETA(DisplayName = "Free Off-hand (loose, ready)")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenDirectionalLocomotionSet
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UAnimSequence> Idle = nullptr;

	// 8-direction Walk loops (Game Animation Sample)
	UPROPERTY() TObjectPtr<UAnimSequence> WalkF  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkFL = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkFR = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkB  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkBL = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkBR = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkL  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkR  = nullptr;

	// 8-direction Run loops (Game Animation Sample)
	UPROPERTY() TObjectPtr<UAnimSequence> RunF  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunFL = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunFR = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunB  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunBL = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunBR = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunL  = nullptr;
	UPROPERTY() TObjectPtr<UAnimSequence> RunR  = nullptr;

	// Sprint forward loop
	UPROPERTY() TObjectPtr<UAnimSequence> SprintF = nullptr;

	bool IsValid() const { return Idle != nullptr && WalkF != nullptr; }
};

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
struct ASHENCOMBAT_API FAshen1PViewLayerState
{
	GENERATED_BODY()

	bool bActive = false;
	float PosWeight = 0.f;
	/** Independent left-arm position IK weight (< 0 mirrors PosWeight for legacy callers; 0 leaves left arm clip-driven). */
	float LeftPosWeight = -1.f;
	float RightRotWeight = 0.f;
	float LeftRotWeight = 0.f;
	/** When true, weights come directly from FAshen1PSwingPath (bypassing 14/s weight lag in NativeUpdateAnimation). */
	bool bDirectWeights = false;
	/** When true, clamp right-arm IK effector reach to <= 0.96 * arm length (path-driven arms only; guard poses untouched). */
	bool bClampRightArmReach = false;
	float SpinePitchDeg = 0.f;
	FQuat CamToCSRot = FQuat::Identity;

	FVector RightTargetCS = FVector::ZeroVector;
	FVector RightPoleCS = FVector::ZeroVector;
	FQuat DesiredRightHandCSRot = FQuat::Identity;
	bool bApplyRightHandRot = false;

	FVector LeftTargetCS = FVector::ZeroVector;
	FVector LeftPoleCS = FVector::ZeroVector;
	FQuat DesiredLeftHandCSRot = FQuat::Identity;
	bool bApplyLeftHandRot = false;
};

/**
 * Grip cylinder in the HAND bone's space, resolved on the game thread from the weapon / shield socket. Socket check and
 * telemetry only (AshenPIE.A0GripAndReadability): the fingers come from the authored hand-pose animations.
 */
USTRUCT()
struct ASHENCOMBAT_API FAshenGripContact
{
	GENERATED_BODY()

	bool bValid = false;
	FVector AxisStartHS = FVector::ZeroVector;
	FVector AxisEndHS = FVector::ZeroVector;
	float GripRadiusCm = 0.f;
	float FingerRadiusCm = 0.f;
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

	/** Previous directional movement clip blended out smoothly on direction/gait changes. */
	const UAnimSequence* PrevWalkSeq = nullptr;
	float PrevWalkTime = 0.f;
	float PrevWalkBlendOutAlpha = 0.f;

	TArray<FAshenAnimSlotSnapshot> ActionSlots;

	/** Optional captured ragdoll pose blended smoothly out during knockdown get-up recovery. */
	FPoseSnapshot RecoveryPoseSnapshot;
	float RecoveryBlendAlpha = 0.f;

	/** One-frame hand-pose animations (authored on the RIGHT hand; the left hand reads the matching _r bones). Null = fingers stay animation-driven. */
	const UAnimSequence* LeftHandPoseSeq = nullptr;
	const UAnimSequence* RightHandPoseSeq = nullptr;
	float HandPoseBlendWeight = 0.f;

	/** Step 3: Shoulder-Rest / Weapon Clearance Control bulk [0..1] + armed flag. */
	float WeaponClearanceBulk = 0.f;
	bool bWeaponClearanceArmed = false;

	/** Local-viewer-only 1P camera-space view layer (Two-Bone IK + upper-spine pitch). */
	FAshen1PViewLayerState FirstPersonViewLayer;

	/** When true (local 1P authored GuardIdle), locomotion walks the lower body while keeping IdleSeq on spine_02+. */
	bool bKeepIdleUpperBodyOnMove = false;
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
	void EnsureHandPoseBoneCache(const FBoneContainer& BoneContainer) const;
	void ApplyHandPoseLayer(FCompactPose& InOutPose, const FBlendedCurve& CurveTemplate, const FBoneContainer& BoneContainer, bool bIsLeftHand,
		const UAnimSequence* PoseSeq, float Weight) const;
	static void ApplyWeaponClearanceControl(FCompactPose& InOutPose, const FBoneContainer& BoneContainer, float ShoulderBulk, bool bIsArmed);
	static void ApplyFirstPersonViewLayer(FCompactPose& InOutPose, const FBoneContainer& BoneContainer, const FAshen1PViewLayerState& ViewLayer);
	static void ApplyForearmTwistDistribution(FCompactPose& InOutPose, const FBoneContainer& BoneContainer);

	struct FCachedHandBoneEntry
	{
		FCompactPoseBoneIndex DstCompactIdx = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex SrcCompactIdx = FCompactPoseBoneIndex(INDEX_NONE);
		int32 DstMeshIdx = INDEX_NONE;
	};
	struct FCachedMetacarpalEntry
	{
		FCompactPoseBoneIndex CompactIdx = FCompactPoseBoneIndex(INDEX_NONE);
		int32 MeshIdx = INDEX_NONE;
	};

	FAshenAnimEvalSnapshot EvalSnapshot;
	/** Cached upper-body compact bone indices (spine_02 and descendants), rebuilt only when BoneContainer serial changes. */
	mutable uint16 CachedUpperBodySerial = 0;
	mutable TArray<FCompactPoseBoneIndex> CachedUpperBodyBones;
	/** Cached left/right hand metacarpal + finger bone maps, rebuilt only when BoneContainer serial changes (zero per-frame string/parent scans). */
	mutable bool bHandPoseCacheBuilt = false;
	mutable uint16 CachedHandPoseSerial = 0;
	mutable TArray<FCachedMetacarpalEntry> CachedMetacarpals[2];
	mutable TArray<FCachedHandBoneEntry> CachedHandBones[2];
};

/**
 * Pure-C++ UAnimInstance with 8-direction velocity-matched locomotion crossfading,
 * smooth multi-slot combat action blending (0.08-0.18s), 30-finger Hand Pose layering,
 * Heavy Windup apex hold, ragdoll recovery pose blending, and bPauseAnims hitstop support.
 */
UCLASS()
class ASHENCOMBAT_API UAshenAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UAshenAnimInstance();

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Sets the Idle & Walk locomotion clips, normalized movement speed [0..1], and stride-matched walk play rate. */
	void SetLocomotionState(UAnimSequence* InIdleAnim, UAnimSequence* InWalkAnim, float InMoveSpeedNorm, float InWalkPlayRate = 1.0f);

	/** Configures an 8-direction Walk/Run/Sprint locomotion set (e.g. Game Animation Sample retargeted to SK_Ashen_MetaHuman). */
	void SetDirectionalLocomotionSet(const FAshenDirectionalLocomotionSet& InSet);

	/** Selects & crossfades the best directional Walk/Run/Sprint clip from actor-local velocity (cm/s). */
	void UpdateDirectionalLocomotion(float ForwardSpeed, float RightSpeed, float WalkRefSpeed = 240.f, float RunRefSpeed = 430.f, float SprintRefSpeed = 620.f);

	/** Configures the layered 30-finger Hand Pose override for left & right MetaHuman hands. */
	void SetHandPoses(EAshenHandPose InLeftHandPose, EAshenHandPose InRightHandPose, float InBlendWeight = 1.0f);

	/** Configures Shoulder-Rest / Weapon Clearance Control based on equipped armor bulk [0..1] & armed state. */
	void SetWeaponClearanceConfig(float InShoulderBulk, bool bInArmed);
	float GetWeaponClearanceBulk() const { return WeaponClearanceBulk; }
	bool IsWeaponClearanceArmed() const { return bWeaponClearanceArmed; }

	/** Configures the local-viewer-only 1P camera-space view layer (Two-Bone IK + upper-spine pitch). */
	void SetFirstPersonViewLayer(const FAshen1PViewLayerState& InState, bool bSnapImmediate = false);
	const FAshen1PViewLayerState& GetFirstPersonViewLayer() const { return FirstPersonViewLayer; }

	/** When true (local 1P authored GuardIdle), keep IdleSeq on the upper body (spine_02+) while lower body walks. */
	void SetKeepIdleUpperBodyOnMove(bool bInKeep);
	bool GetKeepIdleUpperBodyOnMove() const { return bKeepIdleUpperBodyOnMove; }

	/**
	 * One-frame hand-pose animations on SK_Ashen_MetaHuman, posed by eye in Blender (tools/blender/ashen_grip_wrap.py,
	 * exported by tools/blender/export_grip_pose_fbx.py). Authored on the right hand; the left hand mirrors by bone name.
	 * A pose with no entry leaves the fingers animation-driven (ShieldGrip / CastOpen are parked, docs/DECISIONS.md).
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	TMap<EAshenHandPose, TSoftObjectPtr<UAnimSequence>> HandPoseAnims;

	/**
	 * Grip shapes in socket space, for the socket check and the A0 grip measurement. MUST match
	 * tools/pipeline/socket_contract.json "grip_shapes" (AshenPIE.A0GripAndReadability fails if they differ).
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	FVector SwordGripStartCm = FVector(0.f, 0.f, -3.8f);
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	FVector SwordGripEndCm = FVector(0.f, 0.f, 7.6f);
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	float SwordGripRadiusCm = 1.9f;
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	FVector ShieldGripStartCm = FVector(0.f, 0.f, -6.5f);
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	FVector ShieldGripEndCm = FVector(0.f, 0.f, 6.5f);
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	float ShieldGripRadiusCm = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Ashen|Hand Pose")
	float FingerCapsuleRadiusCm = 1.1f;

	/** Last resolved grip contact per hand (for tests/telemetry). Invalid if the socket is missing or on the wrong bone. */
	const FAshenGripContact& GetGripContact(bool bLeftHand) const { return bLeftHand ? LeftGripContact : RightGripContact; }

	EAshenHandPose GetLeftHandPose() const { return LeftHandPose; }
	EAshenHandPose GetRightHandPose() const { return RightHandPose; }
	float GetHandPoseBlendWeight() const { return HandPoseBlendWeight; }
	UAnimSequence* GetCurrentMoveAnim() const { return WalkAnim.Get(); }
	UAnimSequence* GetCurrentIdleAnim() const { return IdleAnim.Get(); }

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

	/** Returns true when the active primary combat action sequence drives capsule translation via Root Motion. */
	bool IsPrimaryActionUsingRootMotion() const;

	/** Consumes and clears the accumulated root motion delta (mesh-local space) from the latest tick. */
	FTransform ConsumeRootMotionDelta();

	/** Returns current stride-matched walk playback rate. */
	float GetWalkPlayRate() const { return WalkPlayRate; }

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

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> PrevWalkAnim;

	UPROPERTY(Transient)
	FAshenDirectionalLocomotionSet DirectionalLocomotionSet;

	/** Keeps all UAnimSequence pointers currently referenced by Proxy snapshot alive from GC. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> KeptAliveActionRefs;

	TArray<FActionSlotState> ActionSlots;

	float IdleTime = 0.f;
	float WalkTime = 0.f;
	float PrevWalkTime = 0.f;
	float PrevWalkBlendOutAlpha = 0.f;
	float WalkPlayRate = 1.0f;
	float MoveSpeedAlpha = 0.f;
	float TargetMoveSpeedNorm = 0.f;
	bool bHoldAtApex = false;

	EAshenHandPose LeftHandPose = EAshenHandPose::None;
	EAshenHandPose RightHandPose = EAshenHandPose::None;
	float HandPoseBlendWeight = 0.f;
	float TargetHandPoseBlendWeight = 0.f;
	FAshenGripContact LeftGripContact;
	FAshenGripContact RightGripContact;
	bool bLoggedGripSocketError = false;

	/** Loaded HandPoseAnims (kept alive for the proxy). */
	UPROPERTY(Transient)
	TMap<EAshenHandPose, TObjectPtr<UAnimSequence>> LoadedHandPoseAnims;
	TSet<EAshenHandPose> ReportedHandPoseProblems;

	/** Loads (once) the pose animation for Pose; logs an Error if a configured asset is missing, a Warning if none is configured. */
	const UAnimSequence* ResolveHandPoseAnim(EAshenHandPose Pose);

	/** Resolves a grip socket into hand-bone space; logs an error once (AGENTS honesty rule 6) if missing/misparented. */
	FAshenGripContact ResolveGripContact(FName SocketName, FName HandBone, const FVector& StartCm, const FVector& EndCm, float RadiusCm);

	float WeaponClearanceBulk = 0.f;
	bool bWeaponClearanceArmed = false;

	FAshen1PViewLayerState FirstPersonViewLayer;
	FAshen1PViewLayerState TargetFirstPersonViewLayer;
	bool bKeepIdleUpperBodyOnMove = false;

	FTransform PendingRootMotionDelta = FTransform::Identity;
	bool bHasPendingRootMotion = false;

	FPoseSnapshot SavedRecoveryPose;
	float RecoveryBlendAlpha = 0.f;
	float RecoveryBlendDuration = 0.55f;
};
