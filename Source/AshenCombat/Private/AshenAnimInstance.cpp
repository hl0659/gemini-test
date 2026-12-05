// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"

bool FAshenAnimInstanceProxy::SampleSequencePose(const UAnimSequence* Sequence, float Time, bool bLoop, FAnimationPoseData& OutPoseData)
{
	if (!Sequence || !Sequence->GetSkeleton())
	{
		return false;
	}

	const FBoneContainer& RequiredBones = OutPoseData.GetPose().GetBoneContainer();
	if (!RequiredBones.IsValid() || Sequence->GetSkeleton() != RequiredBones.GetSkeletonAsset())
	{
		return false;
	}

	FAnimExtractContext ExtractCtx(static_cast<double>(FMath::Max(0.f, Time)), false, FDeltaTimeRecord(), bLoop);
	Sequence->GetAnimationPose(OutPoseData, ExtractCtx);
	return true;
}

bool FAshenAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	if (!BoneContainer.IsValid() || Output.Pose.GetNumBones() <= 0)
	{
		Output.ResetToRefPose();
		return true;
	}

	FAnimationPoseData OutputPoseData(Output);

	// 1. Evaluate base locomotion pose (Idle <-> Walk smooth blend)
	const bool bHasIdle = (EvalSnapshot.IdleSeq != nullptr);
	const bool bHasWalk = (EvalSnapshot.WalkSeq != nullptr);

	if (bHasIdle && bHasWalk && EvalSnapshot.LocomotionBlendAlpha > 0.001f)
	{
		if (EvalSnapshot.LocomotionBlendAlpha >= 0.999f)
		{
			if (!SampleSequencePose(EvalSnapshot.WalkSeq, EvalSnapshot.WalkTime, true, OutputPoseData))
			{
				Output.ResetToRefPose();
			}
		}
		else
		{
			FCompactPose IdlePose;
			FBlendedCurve IdleCurve;
			UE::Anim::FStackAttributeContainer IdleAttributes;
			IdlePose.SetBoneContainer(&BoneContainer);
			IdleCurve.InitFrom(Output.Curve);
			FAnimationPoseData IdleData(IdlePose, IdleCurve, IdleAttributes);

			FCompactPose WalkPose;
			FBlendedCurve WalkCurve;
			UE::Anim::FStackAttributeContainer WalkAttributes;
			WalkPose.SetBoneContainer(&BoneContainer);
			WalkCurve.InitFrom(Output.Curve);
			FAnimationPoseData WalkData(WalkPose, WalkCurve, WalkAttributes);

			const bool bSampledIdle = SampleSequencePose(EvalSnapshot.IdleSeq, EvalSnapshot.IdleTime, true, IdleData);
			const bool bSampledWalk = SampleSequencePose(EvalSnapshot.WalkSeq, EvalSnapshot.WalkTime, true, WalkData);

			if (bSampledIdle && bSampledWalk)
			{
				const float Alpha = FMath::Clamp(EvalSnapshot.LocomotionBlendAlpha, 0.f, 1.f);
				FAnimationRuntime::BlendTwoPosesTogether(IdleData, WalkData, 1.f - Alpha, OutputPoseData);
			}
			else if (bSampledIdle)
			{
				if (!SampleSequencePose(EvalSnapshot.IdleSeq, EvalSnapshot.IdleTime, true, OutputPoseData))
				{
					Output.ResetToRefPose();
				}
			}
			else
			{
				Output.ResetToRefPose();
			}
		}
	}
	else if (bHasIdle)
	{
		if (!SampleSequencePose(EvalSnapshot.IdleSeq, EvalSnapshot.IdleTime, true, OutputPoseData))
		{
			Output.ResetToRefPose();
		}
	}
	else
	{
		Output.ResetToRefPose();
	}

	// 2. Layer active combat action slots smoothly in chronological order
	for (const FAshenAnimSlotSnapshot& Slot : EvalSnapshot.ActionSlots)
	{
		if (!Slot.Seq || Slot.Weight <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		FCompactPose SlotPose;
		FBlendedCurve SlotCurve;
		UE::Anim::FStackAttributeContainer SlotAttributes;
		SlotPose.SetBoneContainer(&BoneContainer);
		SlotCurve.InitFrom(Output.Curve);
		FAnimationPoseData SlotPoseData(SlotPose, SlotCurve, SlotAttributes);

		if (SampleSequencePose(Slot.Seq, Slot.Time, Slot.bLoop, SlotPoseData))
		{
			const float W = FMath::Clamp(Slot.Weight, 0.f, 1.f);
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputPoseData, SlotPoseData, 1.f - W);
		}
	}

	// 3. Optional Ragdoll Get-Up Pose Snapshot smooth blend-out
	if (EvalSnapshot.RecoveryBlendAlpha > KINDA_SMALL_NUMBER
		&& EvalSnapshot.RecoveryPoseSnapshot.bIsValid
		&& EvalSnapshot.RecoveryPoseSnapshot.LocalTransforms.Num() > 0)
	{
		FCompactPose RecoveryPose;
		FBlendedCurve RecoveryCurve;
		UE::Anim::FStackAttributeContainer RecoveryAttributes;
		RecoveryPose.SetBoneContainer(&BoneContainer);
		RecoveryPose.ResetToRefPose();
		RecoveryCurve.InitFrom(Output.Curve);

		for (FCompactPoseBoneIndex CompactIdx : RecoveryPose.ForEachBoneIndex())
		{
			const FMeshPoseBoneIndex MeshIdx = BoneContainer.MakeMeshPoseIndex(CompactIdx);
			if (EvalSnapshot.RecoveryPoseSnapshot.LocalTransforms.IsValidIndex(MeshIdx.GetInt()))
			{
				RecoveryPose[CompactIdx] = EvalSnapshot.RecoveryPoseSnapshot.LocalTransforms[MeshIdx.GetInt()];
			}
		}

		FAnimationPoseData RecoveryPoseData(RecoveryPose, RecoveryCurve, RecoveryAttributes);
		const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(EvalSnapshot.RecoveryBlendAlpha, 0.f, 1.f));
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutputPoseData, RecoveryPoseData, 1.f - SmoothAlpha);
	}

	Output.Pose.NormalizeRotations();
	return true;
}

UAshenAnimInstance::UAshenAnimInstance()
{
	bUseMultiThreadedAnimationUpdate = false;
}

void UAshenAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	SyncProxySnapshot();
}

FAnimInstanceProxy* UAshenAnimInstance::CreateAnimInstanceProxy()
{
	return new FAshenAnimInstanceProxy(this);
}

void UAshenAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void UAshenAnimInstance::SetLocomotionState(UAnimSequence* InIdleAnim, UAnimSequence* InWalkAnim, float InMoveSpeedNorm)
{
	IdleAnim = InIdleAnim;
	WalkAnim = InWalkAnim;
	TargetMoveSpeedNorm = FMath::Clamp(InMoveSpeedNorm, 0.f, 1.f);
	SyncProxySnapshot();
}

void UAshenAnimInstance::PlayCombatAction(UAnimSequence* Sequence, float BlendInSeconds, float BlendOutSeconds, bool bLoop, float PlayRate, bool bAutoBlendOut)
{
	if (!Sequence)
	{
		ReturnToLocomotion(BlendOutSeconds);
		return;
	}

	const float EffectiveFadeOut = FMath::Max(0.02f, BlendInSeconds);
	for (FActionSlotState& Existing : ActionSlots)
	{
		Existing.bIsPrimary = false;
		Existing.TargetWeight = 0.f;
		Existing.BlendOutDuration = EffectiveFadeOut;
	}

	FActionSlotState NewSlot;
	NewSlot.Sequence = Sequence;
	NewSlot.Time = 0.f;
	NewSlot.Weight = (BlendInSeconds <= KINDA_SMALL_NUMBER) ? 1.f : 0.f;
	NewSlot.TargetWeight = 1.f;
	NewSlot.BlendInDuration = FMath::Max(0.f, BlendInSeconds);
	NewSlot.BlendOutDuration = FMath::Max(0.02f, BlendOutSeconds);
	NewSlot.PlayRate = FMath::Max(0.01f, PlayRate);
	NewSlot.bLoop = bLoop;
	NewSlot.bIsPrimary = true;
	NewSlot.bAutoBlendOut = bAutoBlendOut;
	ActionSlots.Add(MoveTemp(NewSlot));

	bHoldAtApex = false;
	SyncProxySnapshot();
}

void UAshenAnimInstance::ReturnToLocomotion(float BlendOutSeconds)
{
	bHoldAtApex = false;
	const float Fade = FMath::Max(0.02f, BlendOutSeconds);
	for (FActionSlotState& Slot : ActionSlots)
	{
		Slot.bIsPrimary = false;
		Slot.TargetWeight = 0.f;
		Slot.BlendOutDuration = Fade;
	}
	SyncProxySnapshot();
}

void UAshenAnimInstance::SetHoldAtApex(bool bHold)
{
	bHoldAtApex = bHold;
}

void UAshenAnimInstance::SetActiveActionPlayRate(float PlayRate)
{
	const float ClampedRate = FMath::Max(0.01f, PlayRate);
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary)
		{
			ActionSlots[Idx].PlayRate = ClampedRate;
			break;
		}
	}
}

float UAshenAnimInstance::GetActiveActionTime() const
{
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary)
		{
			return ActionSlots[Idx].Time;
		}
	}
	return 0.f;
}

float UAshenAnimInstance::GetActiveActionWeight() const
{
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary)
		{
			return ActionSlots[Idx].Weight;
		}
	}
	return 0.f;
}

float UAshenAnimInstance::GetActiveActionPlayRate() const
{
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary)
		{
			return ActionSlots[Idx].PlayRate;
		}
	}
	return 1.f;
}

UAnimSequence* UAshenAnimInstance::GetActiveActionSequence() const
{
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary)
		{
			return ActionSlots[Idx].Sequence.Get();
		}
	}
	return nullptr;
}

void UAshenAnimInstance::CaptureRagdollRecoveryPose(float BlendSeconds)
{
	RecoveryBlendDuration = FMath::Max(0.10f, BlendSeconds);
	SavedRecoveryPose = FPoseSnapshot();
	if (USkeletalMeshComponent* SkelComp = GetSkelMeshComponent())
	{
		SkelComp->SnapshotPose(SavedRecoveryPose);
	}
	RecoveryBlendAlpha = SavedRecoveryPose.bIsValid ? 1.f : 0.f;
	ActionSlots.Reset();
	bHoldAtApex = false;
	SyncProxySnapshot();
}

void UAshenAnimInstance::ResetAnimState()
{
	bHoldAtApex = false;
	IdleTime = 0.f;
	WalkTime = 0.f;
	MoveSpeedAlpha = 0.f;
	TargetMoveSpeedNorm = 0.f;
	RecoveryBlendAlpha = 0.f;
	SavedRecoveryPose = FPoseSnapshot();
	ActionSlots.Reset();
	KeptAliveActionRefs.Reset();
	SyncProxySnapshot();
}

void UAshenAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (const USkeletalMeshComponent* SkelComp = GetSkelMeshComponent())
	{
		if (SkelComp->bPauseAnims)
		{
			return;
		}
	}

	if (DeltaSeconds <= 0.f)
	{
		SyncProxySnapshot();
		return;
	}

	MoveSpeedAlpha = FMath::FInterpTo(MoveSpeedAlpha, TargetMoveSpeedNorm, DeltaSeconds, 10.f);

	if (RecoveryBlendAlpha > 0.f)
	{
		const float Step = DeltaSeconds / FMath::Max(0.10f, RecoveryBlendDuration);
		RecoveryBlendAlpha = FMath::Max(0.f, RecoveryBlendAlpha - Step);
		if (RecoveryBlendAlpha <= KINDA_SMALL_NUMBER)
		{
			RecoveryBlendAlpha = 0.f;
			SavedRecoveryPose = FPoseSnapshot();
		}
	}

	if (IdleAnim)
	{
		const float IdleLen = FMath::Max(0.01f, IdleAnim->GetPlayLength());
		FAnimationRuntime::AdvanceTime(true, DeltaSeconds, IdleTime, IdleLen);
	}
	if (WalkAnim)
	{
		const float WalkLen = FMath::Max(0.01f, WalkAnim->GetPlayLength());
		FAnimationRuntime::AdvanceTime(true, DeltaSeconds, WalkTime, WalkLen);
	}

	for (FActionSlotState& Slot : ActionSlots)
	{
		if (Slot.TargetWeight > Slot.Weight)
		{
			const float Step = (Slot.BlendInDuration > KINDA_SMALL_NUMBER) ? (DeltaSeconds / Slot.BlendInDuration) : 1.f;
			Slot.Weight = FMath::Min(Slot.TargetWeight, Slot.Weight + Step);
		}
		else if (Slot.TargetWeight < Slot.Weight)
		{
			const float Step = (Slot.BlendOutDuration > KINDA_SMALL_NUMBER) ? (DeltaSeconds / Slot.BlendOutDuration) : 1.f;
			Slot.Weight = FMath::Max(Slot.TargetWeight, Slot.Weight - Step);
		}

		if (Slot.Sequence && !(Slot.bIsPrimary && bHoldAtApex))
		{
			const float PlayLen = FMath::Max(0.01f, Slot.Sequence->GetPlayLength());
			FAnimationRuntime::AdvanceTime(Slot.bLoop, DeltaSeconds * Slot.PlayRate, Slot.Time, PlayLen);

			if (!Slot.bLoop && Slot.bAutoBlendOut && Slot.TargetWeight > 0.f)
			{
				const float RemainingRealSeconds = (PlayLen - Slot.Time) / FMath::Max(0.01f, Slot.PlayRate);
				if (RemainingRealSeconds <= Slot.BlendOutDuration)
				{
					Slot.TargetWeight = 0.f;
					Slot.bIsPrimary = false;
				}
			}
		}
	}

	ActionSlots.RemoveAll([](const FActionSlotState& Slot)
	{
		return !Slot.bIsPrimary && Slot.TargetWeight <= 0.f && Slot.Weight <= KINDA_SMALL_NUMBER;
	});

	SyncProxySnapshot();
}

void UAshenAnimInstance::SyncProxySnapshot()
{
	KeptAliveActionRefs.Reset();
	if (IdleAnim)
	{
		KeptAliveActionRefs.Add(IdleAnim);
	}
	if (WalkAnim)
	{
		KeptAliveActionRefs.Add(WalkAnim);
	}

	FAshenAnimEvalSnapshot Snapshot;
	Snapshot.IdleSeq = IdleAnim.Get();
	Snapshot.IdleTime = IdleTime;
	Snapshot.WalkSeq = WalkAnim.Get();
	Snapshot.WalkTime = WalkTime;
	Snapshot.LocomotionBlendAlpha = MoveSpeedAlpha;
	Snapshot.ActionSlots.Reserve(ActionSlots.Num());
	Snapshot.RecoveryBlendAlpha = RecoveryBlendAlpha;
	if (RecoveryBlendAlpha > KINDA_SMALL_NUMBER && SavedRecoveryPose.bIsValid)
	{
		Snapshot.RecoveryPoseSnapshot = SavedRecoveryPose;
	}

	for (const FActionSlotState& Slot : ActionSlots)
	{
		if (Slot.Sequence)
		{
			KeptAliveActionRefs.Add(Slot.Sequence);
		}
		FAshenAnimSlotSnapshot Snap;
		Snap.Seq = Slot.Sequence.Get();
		Snap.Time = Slot.Time;
		Snap.Weight = Slot.Weight;
		Snap.bLoop = Slot.bLoop;
		Snapshot.ActionSlots.Add(Snap);
	}

	GetProxyOnGameThread<FAshenAnimInstanceProxy>().SetSnapshot(Snapshot);
}
