// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAnimInstance.h"
#include "AshenCombatModule.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "TwoBoneIK.h"

bool FAshenAnimInstanceProxy::SampleSequencePose(const UAnimSequence* Sequence, float Time, bool bLoop, FAnimationPoseData& OutPoseData)
{
	if (!Sequence || !Sequence->GetSkeleton())
	{
		return false;
	}

	const FBoneContainer& RequiredBones = OutPoseData.GetPose().GetBoneContainer();
	const USkeleton* TargetSkeleton = RequiredBones.GetSkeletonAsset();
	if (!RequiredBones.IsValid() || !TargetSkeleton)
	{
		return false;
	}
	if (Sequence->GetSkeleton() != TargetSkeleton
#if WITH_EDITOR
		&& !TargetSkeleton->IsCompatibleForEditor(Sequence->GetSkeleton())
#endif
	)
	{
		return false;
	}

	FAnimExtractContext ExtractCtx(static_cast<double>(FMath::Max(0.f, Time)), /*bInExtractRootMotion=*/true, FDeltaTimeRecord(), bLoop);
	Sequence->GetAnimationPose(OutPoseData, ExtractCtx);

	// Hard root-lock + horizontal pelvis drift clamp: UE's GetAnimationPose still leaves root/pelvis
	// horizontal travel in the pose when an asset lacks bEnableRootMotion/bForceRootLock (e.g. Mixamo lunges
	// like A_John_Combat_Attack_02 walking 2m out of the capsule = "ghost body" in 1P!).
	// Capsule displacement is driven by CharacterMovement / ConsumeRootMotionDelta(), never loose mesh drift.
	FCompactPose& Pose = OutPoseData.GetPose();
	if (Pose.GetNumBones() > 0)
	{
		const FCompactPoseBoneIndex RootIdx(0);
		Pose[RootIdx].SetTranslation(FVector::ZeroVector);
		Pose[RootIdx].SetRotation(FQuat::Identity);

		const FReferenceSkeleton& RefSkel = RequiredBones.GetReferenceSkeleton();
		const int32 PelvisMeshIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const TArray<FTransform>& RefBonePose = RefSkel.GetRefBonePose();
		if (PelvisMeshIdx != INDEX_NONE && RefBonePose.IsValidIndex(PelvisMeshIdx))
		{
			const FCompactPoseBoneIndex PelvisIdx = RequiredBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PelvisMeshIdx));
			if (PelvisIdx != INDEX_NONE)
			{
				FVector PelvisT = Pose[PelvisIdx].GetTranslation();
				const FVector RefPelvisT = RefBonePose[PelvisMeshIdx].GetTranslation();
				const FVector2D DeltaXY(PelvisT.X - RefPelvisT.X, PelvisT.Y - RefPelvisT.Y);
				constexpr float MaxPelvisDriftCm = 14.f;
				if (DeltaXY.Size() > MaxPelvisDriftCm)
				{
					const FVector2D ClampedXY = DeltaXY.GetSafeNormal() * MaxPelvisDriftCm;
					PelvisT.X = RefPelvisT.X + ClampedXY.X;
					PelvisT.Y = RefPelvisT.Y + ClampedXY.Y;
					Pose[PelvisIdx].SetTranslation(PelvisT);
				}
			}
		}
	}
	return true;
}

void FAshenAnimInstanceProxy::EnsureHandPoseBoneCache(const FBoneContainer& BoneContainer) const
{
	const uint16 CurSerial = BoneContainer.GetSerialNumber();
	if (bHandPoseCacheBuilt && CachedHandPoseSerial == CurSerial)
	{
		return;
	}

	bHandPoseCacheBuilt = true;
	CachedHandPoseSerial = CurSerial;
	CachedMetacarpals[0].Reset();
	CachedMetacarpals[1].Reset();
	CachedHandBones[0].Reset();
	CachedHandBones[1].Reset();

	const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
	const int32 NumCompact = BoneContainer.GetCompactPoseNumBones();
	static const TCHAR* MetacarpalPrefixes[4] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bIsLeft = (Side == 0);
		const TCHAR* Suffix = bIsLeft ? TEXT("_l") : TEXT("_r");
		const int32 HandMeshIdx = RefSkel.FindBoneIndex(FName(*FString::Printf(TEXT("hand%s"), Suffix)));
		if (HandMeshIdx == INDEX_NONE)
		{
			continue;
		}

		for (const TCHAR* Pref : MetacarpalPrefixes)
		{
			for (const TCHAR* Kind : { TEXT("metacarpal"), TEXT("metacarpal_slide") })
			{
				const int32 MeshBoneIdx = RefSkel.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s%s"), Pref, Kind, Suffix)));
				if (MeshBoneIdx != INDEX_NONE)
				{
					const FCompactPoseBoneIndex CompactIdx = BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBoneIdx));
					if (CompactIdx != INDEX_NONE)
					{
						CachedMetacarpals[Side].Add({ CompactIdx, MeshBoneIdx });
					}
				}
			}
		}

		for (int32 C = 0; C < NumCompact; ++C)
		{
			const FCompactPoseBoneIndex CompactIdx(C);
			const int32 MeshIdx = BoneContainer.MakeMeshPoseIndex(CompactIdx).GetInt();
			bool bUnderHand = false;
			for (int32 P = RefSkel.GetParentIndex(MeshIdx), Guard = 0; P != INDEX_NONE && Guard < 12; P = RefSkel.GetParentIndex(P), ++Guard)
			{
				if (P == HandMeshIdx)
				{
					bUnderHand = true;
					break;
				}
			}
			if (!bUnderHand)
			{
				continue;
			}

			FCompactPoseBoneIndex SrcIdx = CompactIdx;
			if (bIsLeft)
			{
				FString Name = RefSkel.GetBoneName(MeshIdx).ToString();
				if (!Name.EndsWith(TEXT("_l")))
				{
					continue;
				}
				Name.LeftChopInline(2);
				const int32 SrcMeshIdx = RefSkel.FindBoneIndex(FName(*(Name + TEXT("_r"))));
				SrcIdx = (SrcMeshIdx != INDEX_NONE) ? BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(SrcMeshIdx)) : FCompactPoseBoneIndex(INDEX_NONE);
				if (SrcIdx == INDEX_NONE)
				{
					continue;
				}
			}

			CachedHandBones[Side].Add({ CompactIdx, SrcIdx, MeshIdx });
		}
	}
}

void FAshenAnimInstanceProxy::ApplyHandPoseLayer(FCompactPose& InOutPose, const FBlendedCurve& CurveTemplate, const FBoneContainer& BoneContainer,
	bool bIsLeftHand, const UAnimSequence* PoseSeq, float Weight) const
{
	if (!PoseSeq || Weight <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	EnsureHandPoseBoneCache(BoneContainer);
	const int32 Side = bIsLeftHand ? 0 : 1;
	if (CachedMetacarpals[Side].IsEmpty() && CachedHandBones[Side].IsEmpty())
	{
		return;
	}

	// The pose animation is authored on the right hand; sample it once (frame 0) on this bone container.
	FCompactPose HandPose;
	FBlendedCurve HandCurve;
	UE::Anim::FStackAttributeContainer HandAttrs;
	HandPose.SetBoneContainer(&BoneContainer);
	HandCurve.InitFrom(CurveTemplate);
	FAnimationPoseData HandPoseData(HandPose, HandCurve, HandAttrs);
	if (!SampleSequencePose(PoseSeq, 0.f, false, HandPoseData))
	{
		return;   // skeleton mismatch: reported once on the game thread (ResolveHandPoseAnim)
	}

	const float ClampedW = FMath::Clamp(Weight, 0.f, 1.f);
	const TArray<FTransform>& RefBonePose = BoneContainer.GetReferenceSkeleton().GetRefBonePose();

	// Metacarpal reset: lock metacarpals + slide bones to ref before the pose is layered on.
	for (const FCachedMetacarpalEntry& Entry : CachedMetacarpals[Side])
	{
		if (RefBonePose.IsValidIndex(Entry.MeshIdx))
		{
			InOutPose[Entry.CompactIdx] = RefBonePose[Entry.MeshIdx];
		}
	}

	// Every bone under the hand takes the pose's local rotation; translations stay at ref so no finger stretches.
	for (const FCachedHandBoneEntry& Entry : CachedHandBones[Side])
	{
		FTransform& Cur = InOutPose[Entry.DstCompactIdx];
		Cur.SetRotation(FQuat::Slerp(Cur.GetRotation(), HandPose[Entry.SrcCompactIdx].GetRotation(), ClampedW).GetNormalized());
		if (RefBonePose.IsValidIndex(Entry.DstMeshIdx))
		{
			Cur.SetTranslation(FMath::Lerp(Cur.GetTranslation(), RefBonePose[Entry.DstMeshIdx].GetTranslation(), ClampedW));
		}
	}
}

void FAshenAnimInstanceProxy::ApplyWeaponClearanceControl(FCompactPose& InOutPose, const FBoneContainer& BoneContainer, float ShoulderBulk, bool bIsArmed)
{
	const float Bulk = FMath::Clamp(ShoulderBulk, 0.f, 1.f);
	if (Bulk <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
	auto ApplyBoneDelta = [&](const FName BoneName, const FRotator& LocalDelta)
	{
		const int32 MeshIdx = RefSkel.FindBoneIndex(BoneName);
		if (MeshIdx == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex CompactIdx = BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx));
		if (CompactIdx == INDEX_NONE)
		{
			return;
		}
		FTransform& BoneTM = InOutPose[CompactIdx];
		BoneTM.SetRotation((BoneTM.GetRotation() * FQuat(LocalDelta)).GetNormalized());
	};

	// Subtle anatomical abduction & elbow clearance proportional to Gambeson/Pauldron bulk
	// so arms never pinch into thick quilted sleeves/shoulder pads and sword/shield clear the torso cleanly!
	const float ArmOutDeg = (bIsArmed ? 7.5f : 4.5f) * Bulk;
	ApplyBoneDelta(TEXT("upperarm_r"), FRotator(0.f, -ArmOutDeg, -ArmOutDeg * 0.35f));
	ApplyBoneDelta(TEXT("upperarm_l"), FRotator(0.f, +ArmOutDeg, +ArmOutDeg * 0.35f));

	if (bIsArmed)
	{
		// Keep weapon hand slightly rolled away from quilted shoulder/cloak clasp when armed
		ApplyBoneDelta(TEXT("clavicle_r"), FRotator(0.f, 0.f, +2.5f * Bulk));
		ApplyBoneDelta(TEXT("hand_r"),     FRotator(+4.0f * Bulk, 0.f, -5.0f * Bulk));
		ApplyBoneDelta(TEXT("lowerarm_l"), FRotator(0.f, +4.5f * Bulk, 0.f));
	}
}

void FAshenAnimInstanceProxy::ApplyFirstPersonViewLayer(FCompactPose& InOutPose, const FBoneContainer& BoneContainer, const FAshen1PViewLayerState& ViewLayer)
{
	const float RightPosW = FMath::Clamp(ViewLayer.PosWeight, 0.f, 1.f);
	const float LeftPosW  = (ViewLayer.LeftPosWeight >= 0.f) ? FMath::Clamp(ViewLayer.LeftPosWeight, 0.f, 1.f) : RightPosW;
	if (!ViewLayer.bActive || (RightPosW <= KINDA_SMALL_NUMBER && LeftPosW <= KINDA_SMALL_NUMBER && FMath::Abs(ViewLayer.SpinePitchDeg) <= KINDA_SMALL_NUMBER))
	{
		return;
	}

	const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
	auto FindCompactIdx = [&](const FName BoneName) -> FCompactPoseBoneIndex
	{
		const int32 MeshIdx = RefSkel.FindBoneIndex(BoneName);
		return (MeshIdx != INDEX_NONE) ? BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIdx)) : FCompactPoseBoneIndex(INDEX_NONE);
	};

	// 1. Clamped upper-spine pitch follow toward camera pitch (distributed across spine_03..05 before arm IK)
	if (FMath::Abs(ViewLayer.SpinePitchDeg) > KINDA_SMALL_NUMBER)
	{
		static const FName SpineBones[3] = { TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
		static const float SpineFracs[3] = { 0.30f, 0.35f, 0.35f };
		FCSPose<FCompactPose> SpineCS;
		SpineCS.InitPose(InOutPose);

		for (int32 i = 0; i < 3; ++i)
		{
			const FCompactPoseBoneIndex BoneIdx = FindCompactIdx(SpineBones[i]);
			if (BoneIdx == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex ParentIdx = BoneContainer.GetParentBoneIndex(BoneIdx);
			if (ParentIdx == INDEX_NONE)
			{
				continue;
			}
			const float SliceDeg = ViewLayer.SpinePitchDeg * SpineFracs[i];
			const FQuat DeltaCam(FRotator(SliceDeg, 0.f, 0.f));
			const FQuat DeltaCS = (ViewLayer.CamToCSRot * DeltaCam * ViewLayer.CamToCSRot.Inverse()).GetNormalized();

			const FQuat BoneCSRot = SpineCS.GetComponentSpaceTransform(BoneIdx).GetRotation();
			const FQuat ParentCSRot = SpineCS.GetComponentSpaceTransform(ParentIdx).GetRotation();
			const FQuat NewBoneCSRot = (DeltaCS * BoneCSRot).GetNormalized();
			InOutPose[BoneIdx].SetRotation((ParentCSRot.Inverse() * NewBoneCSRot).GetNormalized());
		}
	}

	// 2. Two-Bone IK per arm in Component Space; write back ONLY upperarm/lowerarm/hand local transforms so
	//    all 30 finger phalanges and metacarpals stay rigidly locked to the hand grip.
	if (RightPosW <= KINDA_SMALL_NUMBER && LeftPosW <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(InOutPose);

	auto SolveArmIK = [&](const FName UpperName, const FName LowerName, const FName HandName,
		const FVector& TargetCS, const FVector& PoleCS, float ArmPosW, bool bClampReach,
		bool bApplyRot, const FQuat& DesiredHandCSRot, float RotWeight)
	{
		if (ArmPosW <= KINDA_SMALL_NUMBER)
		{
			return;
		}
		const FCompactPoseBoneIndex UpperIdx = FindCompactIdx(UpperName);
		const FCompactPoseBoneIndex LowerIdx = FindCompactIdx(LowerName);
		const FCompactPoseBoneIndex HandIdx  = FindCompactIdx(HandName);
		if (UpperIdx == INDEX_NONE || LowerIdx == INDEX_NONE || HandIdx == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex UpperParentIdx = BoneContainer.GetParentBoneIndex(UpperIdx);
		if (UpperParentIdx == INDEX_NONE)
		{
			return;
		}

		FTransform UpperCS = CSPose.GetComponentSpaceTransform(UpperIdx);
		FTransform LowerCS = CSPose.GetComponentSpaceTransform(LowerIdx);
		FTransform HandCS  = CSPose.GetComponentSpaceTransform(HandIdx);
		const FTransform UpperParentCS = CSPose.GetComponentSpaceTransform(UpperParentIdx);
		const FQuat OrigHandCSRot = HandCS.GetRotation();

		FVector BlendedEffector = FMath::Lerp(HandCS.GetLocation(), TargetCS, ArmPosW);
		if (bClampReach)
		{
			const float UpperLen = FVector::Dist(UpperCS.GetLocation(), LowerCS.GetLocation());
			const float LowerLen = FVector::Dist(LowerCS.GetLocation(), HandCS.GetLocation());
			const float MaxReach = 0.96f * (UpperLen + LowerLen);
			const FVector FromShoulder = BlendedEffector - UpperCS.GetLocation();
			const float Dist = FromShoulder.Size();
			if (MaxReach > KINDA_SMALL_NUMBER && Dist > MaxReach)
			{
				BlendedEffector = UpperCS.GetLocation() + FromShoulder * (MaxReach / Dist);
			}
		}
		AnimationCore::SolveTwoBoneIK(UpperCS, LowerCS, HandCS, PoleCS, BlendedEffector, /*bAllowStretching=*/false, 1.0, 1.0);

		const float ClampedRotW = FMath::Clamp(RotWeight, 0.f, 1.f);
		if (bApplyRot && ClampedRotW > KINDA_SMALL_NUMBER)
		{
			HandCS.SetRotation(FQuat::Slerp(OrigHandCSRot, DesiredHandCSRot, ClampedRotW).GetNormalized());
		}

		InOutPose[UpperIdx] = UpperCS.GetRelativeTransform(UpperParentCS);
		InOutPose[LowerIdx] = LowerCS.GetRelativeTransform(UpperCS);
		InOutPose[HandIdx]  = HandCS.GetRelativeTransform(LowerCS);
	};

	SolveArmIK(TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
		ViewLayer.RightTargetCS, ViewLayer.RightPoleCS, RightPosW, ViewLayer.bClampRightArmReach,
		ViewLayer.bApplyRightHandRot, ViewLayer.DesiredRightHandCSRot, ViewLayer.RightRotWeight);

	SolveArmIK(TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
		ViewLayer.LeftTargetCS, ViewLayer.LeftPoleCS, LeftPosW, false,
		ViewLayer.bApplyLeftHandRot, ViewLayer.DesiredLeftHandCSRot, ViewLayer.LeftRotWeight);
}

void FAshenAnimInstanceProxy::ApplyForearmTwistDistribution(FCompactPose& InOutPose, const FBoneContainer& BoneContainer)
{
	// NOTE (A0 Review Nit #5): Intentionally overwrites lowerarm_twist_01/02 every frame because current
	// retargeted John clips carry zero twist tracks. When A2's AnimBP introduces authored twist curves or
	// post-process twist rigs that drive these bones directly, gate or disable this pass to avoid double-driving.
	const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
	const TArray<FTransform>& RefBonePose = RefSkel.GetRefBonePose();

	auto DistributeSide = [&](const TCHAR* HandName, const TCHAR* Twist01Name, const TCHAR* Twist02Name)
	{
		const int32 HandMeshIdx = RefSkel.FindBoneIndex(FName(HandName));
		const int32 T1MeshIdx   = RefSkel.FindBoneIndex(FName(Twist01Name));
		const int32 T2MeshIdx   = RefSkel.FindBoneIndex(FName(Twist02Name));
		if (HandMeshIdx == INDEX_NONE || !RefBonePose.IsValidIndex(HandMeshIdx))
		{
			return;
		}
		const FCompactPoseBoneIndex HandIdx = BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(HandMeshIdx));
		if (HandIdx == INDEX_NONE)
		{
			return;
		}

		// Extract pronation/supination twist delta of hand relative to its ref pose along forearm longitudinal axis (+X)
		const FQuat RefHandQ = RefBonePose[HandMeshIdx].GetRotation();
		FQuat HandDeltaQ = RefHandQ.Inverse() * InOutPose[HandIdx].GetRotation();
		HandDeltaQ.EnforceShortestArcWith(FQuat::Identity);
		FQuat SwingQ, TwistQ;
		HandDeltaQ.ToSwingTwist(FVector(1.f, 0.f, 0.f), SwingQ, TwistQ);
		TwistQ.EnforceShortestArcWith(FQuat::Identity);

		auto ApplyTwist = [&](int32 TwistMeshIdx, float Ratio)
		{
			if (TwistMeshIdx == INDEX_NONE || !RefBonePose.IsValidIndex(TwistMeshIdx)) { return; }
			const FCompactPoseBoneIndex TwistIdx = BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(TwistMeshIdx));
			if (TwistIdx == INDEX_NONE) { return; }
			const FQuat RefTwistQ = RefBonePose[TwistMeshIdx].GetRotation();
			const FQuat PartialTwist = FQuat::Slerp(FQuat::Identity, TwistQ, Ratio).GetNormalized();
			InOutPose[TwistIdx].SetRotation((RefTwistQ * PartialTwist).GetNormalized());
		};

		ApplyTwist(T1MeshIdx, 0.35f);
		ApplyTwist(T2MeshIdx, 0.70f);
	};

	DistributeSide(TEXT("hand_l"), TEXT("lowerarm_twist_01_l"), TEXT("lowerarm_twist_02_l"));
	DistributeSide(TEXT("hand_r"), TEXT("lowerarm_twist_01_r"), TEXT("lowerarm_twist_02_r"));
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

	// 1. Evaluate base locomotion pose (Idle <-> Directional Walk/Run/Sprint smooth blend + crossfade)
	const bool bHasIdle = (EvalSnapshot.IdleSeq != nullptr);
	const bool bHasWalk = (EvalSnapshot.WalkSeq != nullptr);

	auto SampleMovePose = [&](FAnimationPoseData& MoveOut) -> bool
	{
		if (!SampleSequencePose(EvalSnapshot.WalkSeq, EvalSnapshot.WalkTime, true, MoveOut))
		{
			return false;
		}
		if (EvalSnapshot.PrevWalkSeq && EvalSnapshot.PrevWalkBlendOutAlpha > KINDA_SMALL_NUMBER)
		{
			FCompactPose PrevPose;
			FBlendedCurve PrevCurve;
			UE::Anim::FStackAttributeContainer PrevAttrs;
			PrevPose.SetBoneContainer(&BoneContainer);
			PrevCurve.InitFrom(Output.Curve);
			FAnimationPoseData PrevData(PrevPose, PrevCurve, PrevAttrs);
			if (SampleSequencePose(EvalSnapshot.PrevWalkSeq, EvalSnapshot.PrevWalkTime, true, PrevData))
			{
				const float PrevW = FMath::Clamp(EvalSnapshot.PrevWalkBlendOutAlpha, 0.f, 1.f);
				FAnimationRuntime::BlendTwoPosesTogetherInPlace(MoveOut, PrevData, 1.f - PrevW);
			}
		}
		return true;
	};

	if (bHasIdle && bHasWalk && EvalSnapshot.LocomotionBlendAlpha > 0.001f)
	{
		if (EvalSnapshot.LocomotionBlendAlpha >= 0.999f && !EvalSnapshot.bKeepIdleUpperBodyOnMove)
		{
			if (!SampleMovePose(OutputPoseData))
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
			const bool bSampledWalk = SampleMovePose(WalkData);

			if (bSampledIdle && bSampledWalk)
			{
				const float Alpha = FMath::Clamp(EvalSnapshot.LocomotionBlendAlpha, 0.f, 1.f);
				FAnimationRuntime::BlendTwoPosesTogether(IdleData, WalkData, 1.f - Alpha, OutputPoseData);

				// Local 1P authored GuardIdle: keep upper body (spine_02 and descendants) on GuardIdle with
				// 15% walk bob blended through so sword & off-hand framing stay solid while legs walk in 8 directions.
				if (EvalSnapshot.bKeepIdleUpperBodyOnMove)
				{
					const uint16 ContainerSerial = BoneContainer.GetSerialNumber();
					if (CachedUpperBodySerial != ContainerSerial || CachedUpperBodyBones.IsEmpty())
					{
						CachedUpperBodySerial = ContainerSerial;
						CachedUpperBodyBones.Reset();
						const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
						const int32 SpineSplitIdx = RefSkel.FindBoneIndex(TEXT("spine_02"));
						if (SpineSplitIdx != INDEX_NONE)
						{
							for (const FCompactPoseBoneIndex CompactIdx : Output.Pose.ForEachBoneIndex())
							{
								const int32 MeshIdx = BoneContainer.MakeMeshPoseIndex(CompactIdx).GetInt();
								bool bIsUpper = (MeshIdx == SpineSplitIdx);
								for (int32 P = RefSkel.GetParentIndex(MeshIdx), Guard = 0; !bIsUpper && P != INDEX_NONE && Guard < 24; P = RefSkel.GetParentIndex(P), ++Guard)
								{
									if (P == SpineSplitIdx)
									{
										bIsUpper = true;
									}
								}
								if (bIsUpper)
								{
									CachedUpperBodyBones.Add(CompactIdx);
								}
							}
						}
					}

					constexpr float UpperIdleWeight = 0.85f;
					for (const FCompactPoseBoneIndex CompactIdx : CachedUpperBodyBones)
					{
						FTransform& Cur = Output.Pose[CompactIdx];
						const FTransform& IdleTM = IdlePose[CompactIdx];
						Cur.SetRotation(FQuat::Slerp(Cur.GetRotation(), IdleTM.GetRotation(), UpperIdleWeight).GetNormalized());
						Cur.SetTranslation(FMath::Lerp(Cur.GetTranslation(), IdleTM.GetTranslation(), UpperIdleWeight));
					}
				}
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

	// 4. Authored hand poses (one-frame animations) layered onto the finger bones
	if (EvalSnapshot.HandPoseBlendWeight > KINDA_SMALL_NUMBER)
	{
		ApplyHandPoseLayer(Output.Pose, Output.Curve, BoneContainer, true,  EvalSnapshot.LeftHandPoseSeq,  EvalSnapshot.HandPoseBlendWeight);
		ApplyHandPoseLayer(Output.Pose, Output.Curve, BoneContainer, false, EvalSnapshot.RightHandPoseSeq, EvalSnapshot.HandPoseBlendWeight);
	}

	// 5. Step 3: Shoulder-Rest / Weapon Clearance Control (bulk-aware arm/weapon clearance in idle & locomotion;
	//    yields smoothly to optical mocap combat trajectories during active swings so blade hitboxes stay 100% exact!)
	if (EvalSnapshot.WeaponClearanceBulk > KINDA_SMALL_NUMBER)
	{
		float MaxActionW = 0.f;
		for (const FAshenAnimSlotSnapshot& Slot : EvalSnapshot.ActionSlots)
		{
			MaxActionW = FMath::Max(MaxActionW, Slot.Weight);
		}
		const float EffectiveBulk = EvalSnapshot.WeaponClearanceBulk * FMath::Clamp(1.f - MaxActionW, 0.f, 1.f);
		if (EffectiveBulk > KINDA_SMALL_NUMBER)
		{
			ApplyWeaponClearanceControl(Output.Pose, BoneContainer, EffectiveBulk, EvalSnapshot.bWeaponClearanceArmed);
		}
	}

	// 6. Local-viewer-only 1P camera-space view layer (before forearm twist so twist follows IK'd wrists)
	if (EvalSnapshot.FirstPersonViewLayer.bActive)
	{
		ApplyFirstPersonViewLayer(Output.Pose, BoneContainer, EvalSnapshot.FirstPersonViewLayer);
	}

	// 7. Analytical forearm swing-twist distribution (prevents wrist candy-wrapping on retargeted clips with zero twist tracks)
	ApplyForearmTwistDistribution(Output.Pose, BoneContainer);

	Output.Pose.NormalizeRotations();
	return true;
}

UAshenAnimInstance::UAshenAnimInstance()
{
	bUseMultiThreadedAnimationUpdate = false;

	auto PoseAnim = [](const TCHAR* Name)
	{
		return TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("/Game/Art/Animations/JohnAshenSpire/HandPoses/%s.%s"), Name, Name)));
	};
	HandPoseAnims.Add(EAshenHandPose::RelaxedOpen,  PoseAnim(TEXT("A_John_Hand_Relaxed")));
	HandPoseAnims.Add(EAshenHandPose::FistClosed,   PoseAnim(TEXT("A_John_Hand_FistTight")));
	HandPoseAnims.Add(EAshenHandPose::SwordGrip,    PoseAnim(TEXT("A_John_Grip_ArmingSword")));
	HandPoseAnims.Add(EAshenHandPose::OffhandReady, PoseAnim(TEXT("A_John_Hand_OffhandReady")));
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

void UAshenAnimInstance::SetLocomotionState(UAnimSequence* InIdleAnim, UAnimSequence* InWalkAnim, float InMoveSpeedNorm, float InWalkPlayRate)
{
	IdleAnim = InIdleAnim;
	if (InWalkAnim != WalkAnim)
	{
		if (WalkAnim && MoveSpeedAlpha > 0.05f)
		{
			PrevWalkAnim = WalkAnim;
			PrevWalkTime = WalkTime;
			PrevWalkBlendOutAlpha = 1.0f;
		}
		WalkAnim = InWalkAnim;
		if (WalkAnim && PrevWalkAnim)
		{
			// Phase-match normalized cycle progress to prevent foot pop on direction change
			const float PrevLen = FMath::Max(0.01f, PrevWalkAnim->GetPlayLength());
			const float NewLen = FMath::Max(0.01f, WalkAnim->GetPlayLength());
			WalkTime = FMath::Fmod(PrevWalkTime / PrevLen, 1.0f) * NewLen;
		}
	}
	TargetMoveSpeedNorm = FMath::Clamp(InMoveSpeedNorm, 0.f, 1.f);
	WalkPlayRate = FMath::Clamp(InWalkPlayRate, 0.35f, 2.0f);
	SyncProxySnapshot();
}

void UAshenAnimInstance::SetDirectionalLocomotionSet(const FAshenDirectionalLocomotionSet& InSet)
{
	DirectionalLocomotionSet = InSet;
	if (DirectionalLocomotionSet.Idle)
	{
		IdleAnim = DirectionalLocomotionSet.Idle;
	}
	if (!WalkAnim && DirectionalLocomotionSet.WalkF)
	{
		WalkAnim = DirectionalLocomotionSet.WalkF;
	}
	SyncProxySnapshot();
}

void UAshenAnimInstance::UpdateDirectionalLocomotion(float ForwardSpeed, float RightSpeed, float WalkRefSpeed, float RunRefSpeed, float SprintRefSpeed)
{
	if (!DirectionalLocomotionSet.IsValid())
	{
		return;
	}

	const float Speed2D = FMath::Sqrt(ForwardSpeed * ForwardSpeed + RightSpeed * RightSpeed);
	if (Speed2D < 12.f)
	{
		SetLocomotionState(DirectionalLocomotionSet.Idle, WalkAnim ? WalkAnim.Get() : DirectionalLocomotionSet.WalkF.Get(), 0.f, 1.0f);
		return;
	}

	// Local angle in degrees: 0 = F, +90 = R, -90 = L, +/-180 = B
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(RightSpeed, ForwardSpeed));
	const bool bUseSprint = (Speed2D >= (RunRefSpeed + SprintRefSpeed) * 0.5f) && (FMath::Abs(AngleDeg) <= 55.f) && (DirectionalLocomotionSet.SprintF != nullptr);
	const bool bUseRun    = !bUseSprint && (Speed2D >= (WalkRefSpeed + RunRefSpeed) * 0.5f) && (DirectionalLocomotionSet.RunF != nullptr);

	auto PickOctant = [&](UAnimSequence* F, UAnimSequence* FR, UAnimSequence* R, UAnimSequence* BR,
	                      UAnimSequence* B, UAnimSequence* BL, UAnimSequence* L, UAnimSequence* FL) -> UAnimSequence*
	{
		UAnimSequence* Picked = F;
		if (AngleDeg >= -22.5f && AngleDeg < 22.5f)        { Picked = F; }
		else if (AngleDeg >= 22.5f && AngleDeg < 67.5f)    { Picked = FR; }
		else if (AngleDeg >= 67.5f && AngleDeg < 112.5f)   { Picked = R; }
		else if (AngleDeg >= 112.5f && AngleDeg < 157.5f)  { Picked = BR; }
		else if (AngleDeg >= 157.5f || AngleDeg < -157.5f) { Picked = B; }
		else if (AngleDeg >= -157.5f && AngleDeg < -112.5f){ Picked = BL; }
		else if (AngleDeg >= -112.5f && AngleDeg < -67.5f) { Picked = L; }
		else                                                { Picked = FL; }
		return Picked ? Picked : F;
	};

	UAnimSequence* DesiredMove = nullptr;
	float RefGaitSpeed = WalkRefSpeed;
	if (bUseSprint)
	{
		DesiredMove = DirectionalLocomotionSet.SprintF;
		RefGaitSpeed = SprintRefSpeed;
	}
	else if (bUseRun)
	{
		DesiredMove = PickOctant(
			DirectionalLocomotionSet.RunF,  DirectionalLocomotionSet.RunFR, DirectionalLocomotionSet.RunR, DirectionalLocomotionSet.RunBR,
			DirectionalLocomotionSet.RunB,  DirectionalLocomotionSet.RunBL, DirectionalLocomotionSet.RunL, DirectionalLocomotionSet.RunFL);
		RefGaitSpeed = RunRefSpeed;
	}
	else
	{
		DesiredMove = PickOctant(
			DirectionalLocomotionSet.WalkF,  DirectionalLocomotionSet.WalkFR, DirectionalLocomotionSet.WalkR, DirectionalLocomotionSet.WalkBR,
			DirectionalLocomotionSet.WalkB,  DirectionalLocomotionSet.WalkBL, DirectionalLocomotionSet.WalkL, DirectionalLocomotionSet.WalkFL);
		RefGaitSpeed = WalkRefSpeed;
	}

	const float SpeedNorm = FMath::Clamp(Speed2D / FMath::Max(1.f, WalkRefSpeed * 0.65f), 0.f, 1.f);
	const float PlayRate = FMath::Clamp(Speed2D / FMath::Max(1.f, RefGaitSpeed), 0.72f, 1.38f);
	SetLocomotionState(DirectionalLocomotionSet.Idle, DesiredMove, SpeedNorm, PlayRate);
}

void UAshenAnimInstance::SetHandPoses(EAshenHandPose InLeftHandPose, EAshenHandPose InRightHandPose, float InBlendWeight)
{
	LeftHandPose = InLeftHandPose;
	RightHandPose = InRightHandPose;
	TargetHandPoseBlendWeight = FMath::Clamp(InBlendWeight, 0.f, 1.f);
	if (HandPoseBlendWeight <= KINDA_SMALL_NUMBER && TargetHandPoseBlendWeight > 0.f)
	{
		HandPoseBlendWeight = TargetHandPoseBlendWeight;
	}
	SyncProxySnapshot();
}

void UAshenAnimInstance::SetWeaponClearanceConfig(float InShoulderBulk, bool bInArmed)
{
	WeaponClearanceBulk = FMath::Clamp(InShoulderBulk, 0.f, 1.f);
	bWeaponClearanceArmed = bInArmed;
	SyncProxySnapshot();
}

void UAshenAnimInstance::SetFirstPersonViewLayer(const FAshen1PViewLayerState& InState, bool bSnapImmediate)
{
	TargetFirstPersonViewLayer = InState;
	if (bSnapImmediate || InState.bDirectWeights || !FirstPersonViewLayer.bActive || !InState.bActive)
	{
		FirstPersonViewLayer = InState;
	}
	else
	{
		// Keep camera-space targets & rotations locked to current frame (zero lag on mouse look); smooth only blend weights
		FirstPersonViewLayer.bActive = InState.bActive;
		FirstPersonViewLayer.bDirectWeights = false;
		FirstPersonViewLayer.bClampRightArmReach = InState.bClampRightArmReach;
		FirstPersonViewLayer.SpinePitchDeg = InState.SpinePitchDeg;
		FirstPersonViewLayer.CamToCSRot = InState.CamToCSRot;
		FirstPersonViewLayer.RightTargetCS = InState.RightTargetCS;
		FirstPersonViewLayer.RightPoleCS = InState.RightPoleCS;
		FirstPersonViewLayer.DesiredRightHandCSRot = InState.DesiredRightHandCSRot;
		FirstPersonViewLayer.bApplyRightHandRot = InState.bApplyRightHandRot;
		FirstPersonViewLayer.LeftTargetCS = InState.LeftTargetCS;
		FirstPersonViewLayer.LeftPoleCS = InState.LeftPoleCS;
		FirstPersonViewLayer.DesiredLeftHandCSRot = InState.DesiredLeftHandCSRot;
		FirstPersonViewLayer.bApplyLeftHandRot = InState.bApplyLeftHandRot;
	}
	SyncProxySnapshot();
}

void UAshenAnimInstance::SetKeepIdleUpperBodyOnMove(bool bInKeep)
{
	if (bKeepIdleUpperBodyOnMove != bInKeep)
	{
		bKeepIdleUpperBodyOnMove = bInKeep;
		SyncProxySnapshot();
	}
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

bool UAshenAnimInstance::IsPrimaryActionUsingRootMotion() const
{
	for (int32 Idx = ActionSlots.Num() - 1; Idx >= 0; --Idx)
	{
		if (ActionSlots[Idx].bIsPrimary && ActionSlots[Idx].Sequence)
		{
			return ActionSlots[Idx].Sequence->bEnableRootMotion && ActionSlots[Idx].Weight > 0.1f;
		}
	}
	return false;
}

FTransform UAshenAnimInstance::ConsumeRootMotionDelta()
{
	if (!bHasPendingRootMotion)
	{
		return FTransform::Identity;
	}
	const FTransform Out = PendingRootMotionDelta;
	PendingRootMotionDelta = FTransform::Identity;
	bHasPendingRootMotion = false;
	return Out;
}

void UAshenAnimInstance::ResetAnimState()
{
	bHoldAtApex = false;
	IdleTime = 0.f;
	WalkTime = 0.f;
	PrevWalkTime = 0.f;
	PrevWalkBlendOutAlpha = 0.f;
	PrevWalkAnim = nullptr;
	WalkPlayRate = 1.0f;
	MoveSpeedAlpha = 0.f;
	TargetMoveSpeedNorm = 0.f;
	RecoveryBlendAlpha = 0.f;
	SavedRecoveryPose = FPoseSnapshot();
	PendingRootMotionDelta = FTransform::Identity;
	bHasPendingRootMotion = false;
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
	HandPoseBlendWeight = FMath::FInterpTo(HandPoseBlendWeight, TargetHandPoseBlendWeight, DeltaSeconds, 14.f);
	if (TargetFirstPersonViewLayer.bActive)
	{
		if (TargetFirstPersonViewLayer.bDirectWeights)
		{
			FirstPersonViewLayer.PosWeight      = TargetFirstPersonViewLayer.PosWeight;
			FirstPersonViewLayer.LeftPosWeight  = TargetFirstPersonViewLayer.LeftPosWeight;
			FirstPersonViewLayer.RightRotWeight = TargetFirstPersonViewLayer.RightRotWeight;
			FirstPersonViewLayer.LeftRotWeight  = TargetFirstPersonViewLayer.LeftRotWeight;
		}
		else
		{
			FirstPersonViewLayer.PosWeight      = FMath::FInterpTo(FirstPersonViewLayer.PosWeight,      TargetFirstPersonViewLayer.PosWeight,      DeltaSeconds, 14.f);
			FirstPersonViewLayer.LeftPosWeight  = TargetFirstPersonViewLayer.LeftPosWeight;
			FirstPersonViewLayer.RightRotWeight = FMath::FInterpTo(FirstPersonViewLayer.RightRotWeight, TargetFirstPersonViewLayer.RightRotWeight, DeltaSeconds, 14.f);
			FirstPersonViewLayer.LeftRotWeight  = FMath::FInterpTo(FirstPersonViewLayer.LeftRotWeight,  TargetFirstPersonViewLayer.LeftRotWeight,  DeltaSeconds, 14.f);
		}
	}

	if (PrevWalkBlendOutAlpha > 0.f)
	{
		PrevWalkBlendOutAlpha = FMath::Max(0.f, PrevWalkBlendOutAlpha - DeltaSeconds / 0.16f);
		if (PrevWalkAnim)
		{
			const float PrevLen = FMath::Max(0.01f, PrevWalkAnim->GetPlayLength());
			FAnimationRuntime::AdvanceTime(true, DeltaSeconds * WalkPlayRate, PrevWalkTime, PrevLen);
		}
		if (PrevWalkBlendOutAlpha <= KINDA_SMALL_NUMBER)
		{
			PrevWalkBlendOutAlpha = 0.f;
			PrevWalkAnim = nullptr;
		}
	}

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
		FAnimationRuntime::AdvanceTime(true, DeltaSeconds * WalkPlayRate, WalkTime, WalkLen);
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
			const float PrevTime = Slot.Time;
			const float DeltaAnim = DeltaSeconds * Slot.PlayRate;
			FAnimationRuntime::AdvanceTime(Slot.bLoop, DeltaAnim, Slot.Time, PlayLen);

			if (Slot.bIsPrimary && Slot.Sequence->bEnableRootMotion && Slot.Weight > KINDA_SMALL_NUMBER && DeltaAnim > KINDA_SMALL_NUMBER)
			{
				const double EndT = Slot.bLoop
					? static_cast<double>(PrevTime + DeltaAnim)
					: static_cast<double>(FMath::Min(PlayLen, PrevTime + DeltaAnim));
				if (EndT > static_cast<double>(PrevTime) + 1e-5)
				{
					FAnimExtractContext RMContext(static_cast<double>(PrevTime), true, FDeltaTimeRecord(), Slot.bLoop);
					const FTransform RawDelta = Slot.Sequence->ExtractRootMotionFromRange(static_cast<double>(PrevTime), EndT, RMContext);
					const FVector ScaledTrans = RawDelta.GetTranslation() * FMath::Clamp(Slot.Weight, 0.f, 1.f);
					if (!ScaledTrans.IsNearlyZero(1e-4f))
					{
						PendingRootMotionDelta.AddToTranslation(ScaledTrans);
						bHasPendingRootMotion = true;
					}
				}
			}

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
	if (PrevWalkAnim)
	{
		KeptAliveActionRefs.Add(PrevWalkAnim);
	}

	FAshenAnimEvalSnapshot Snapshot;
	Snapshot.IdleSeq = IdleAnim.Get();
	Snapshot.IdleTime = IdleTime;
	Snapshot.WalkSeq = WalkAnim.Get();
	Snapshot.WalkTime = WalkTime;
	Snapshot.LocomotionBlendAlpha = MoveSpeedAlpha;
	Snapshot.PrevWalkSeq = PrevWalkAnim.Get();
	Snapshot.PrevWalkTime = PrevWalkTime;
	Snapshot.PrevWalkBlendOutAlpha = PrevWalkBlendOutAlpha;
	Snapshot.ActionSlots.Reserve(ActionSlots.Num());
	Snapshot.RecoveryBlendAlpha = RecoveryBlendAlpha;
	if (RecoveryBlendAlpha > KINDA_SMALL_NUMBER && SavedRecoveryPose.bIsValid)
	{
		Snapshot.RecoveryPoseSnapshot = SavedRecoveryPose;
	}
	Snapshot.LeftHandPoseSeq = ResolveHandPoseAnim(LeftHandPose);
	Snapshot.RightHandPoseSeq = ResolveHandPoseAnim(RightHandPose);
	Snapshot.HandPoseBlendWeight = HandPoseBlendWeight;
	LeftGripContact = (LeftHandPose == EAshenHandPose::ShieldGrip)
		? ResolveGripContact(TEXT("shield_hand_l_socket"), TEXT("hand_l"), ShieldGripStartCm, ShieldGripEndCm, ShieldGripRadiusCm)
		: FAshenGripContact();
	RightGripContact = (RightHandPose == EAshenHandPose::SwordGrip)
		? ResolveGripContact(TEXT("weapon_r_socket"), TEXT("hand_r"), SwordGripStartCm, SwordGripEndCm, SwordGripRadiusCm)
		: FAshenGripContact();
	Snapshot.WeaponClearanceBulk = WeaponClearanceBulk;
	Snapshot.bWeaponClearanceArmed = bWeaponClearanceArmed;
	Snapshot.FirstPersonViewLayer = FirstPersonViewLayer;
	Snapshot.bKeepIdleUpperBodyOnMove = bKeepIdleUpperBodyOnMove;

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

const UAnimSequence* UAshenAnimInstance::ResolveHandPoseAnim(EAshenHandPose Pose)
{
	if (Pose == EAshenHandPose::None)
	{
		return nullptr;
	}
	if (const TObjectPtr<UAnimSequence>* Loaded = LoadedHandPoseAnims.Find(Pose))
	{
		return Loaded->Get();
	}
	if (ReportedHandPoseProblems.Contains(Pose))
	{
		return nullptr;
	}

	const UEnum* PoseEnum = StaticEnum<EAshenHandPose>();
	const FString PoseName = PoseEnum ? PoseEnum->GetNameStringByValue(static_cast<int64>(Pose)) : TEXT("?");
	const TSoftObjectPtr<UAnimSequence>* Soft = HandPoseAnims.Find(Pose);
	if (!Soft || Soft->IsNull())
	{
		// Deliberately unposed (shield / spell hands are parked, docs/DECISIONS.md): fingers stay animation-driven.
		// An intended state, not a broken asset, so it is logged once per process at Log level.
		ReportedHandPoseProblems.Add(Pose);
		static TSet<EAshenHandPose> LoggedUnposed;
		if (!LoggedUnposed.Contains(Pose))
		{
			LoggedUnposed.Add(Pose);
			UE_LOG(LogAshenCombat, Log, TEXT("Hand pose %s has no pose animation in HandPoseAnims (parked); fingers stay animation-driven."), *PoseName);
		}
		return nullptr;
	}

	UAnimSequence* Seq = Soft->LoadSynchronous();
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeleton* MeshSkeleton = (Comp && Comp->GetSkeletalMeshAsset()) ? Comp->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
	if (!Seq)
	{
		ReportedHandPoseProblems.Add(Pose);
		UE_LOG(LogAshenCombat, Error, TEXT("Hand pose %s: animation %s is missing. Import it with tools/ue5_import_hand_poses.py."), *PoseName, *Soft->ToString());
		return nullptr;
	}
	if (MeshSkeleton && Seq->GetSkeleton() != MeshSkeleton)
	{
		// Other skeletons (e.g. SKM_Enemy_Swordsman) cannot sample SK_Ashen_MetaHuman poses.
		ReportedHandPoseProblems.Add(Pose);
		UE_LOG(LogAshenCombat, Warning, TEXT("Hand pose %s: %s is on skeleton %s, mesh %s uses %s; fingers stay animation-driven."),
			*PoseName, *GetNameSafe(Seq), *GetNameSafe(Seq->GetSkeleton()), *GetNameSafe(Comp->GetSkeletalMeshAsset()), *GetNameSafe(MeshSkeleton));
		return nullptr;
	}
	LoadedHandPoseAnims.Add(Pose, Seq);
	return Seq;
}

FAshenGripContact UAshenAnimInstance::ResolveGripContact(FName SocketName, FName HandBone, const FVector& StartCm, const FVector& EndCm, float RadiusCm)
{
	FAshenGripContact Out;
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMeshSocket* Socket = Comp ? Comp->GetSocketByName(SocketName) : nullptr;
	if (!Socket || Socket->BoneName != HandBone)
	{
		// Warning, not Error: logic tests run hand poses on meshes without gear sockets. A0GripAndReadability asserts
		// the contact is valid on John, so a missing socket still fails a test there.
		if (Comp && Comp->GetSkinnedAsset() && !bLoggedGripSocketError)
		{
			bLoggedGripSocketError = true;
			UE_LOG(LogAshenCombat, Warning, TEXT("Grip contact: socket %s %s on %s (socket check only; fingers come from the hand-pose animations)."),
				*SocketName.ToString(), Socket ? *FString::Printf(TEXT("is on bone %s, expected %s"), *Socket->BoneName.ToString(), *HandBone.ToString()) : TEXT("missing"),
				*GetNameSafe(Comp->GetSkinnedAsset()));
		}
		return Out;
	}
	const FTransform SocketInHand = Socket->GetSocketLocalTransform();
	Out.AxisStartHS = SocketInHand.TransformPosition(StartCm);
	Out.AxisEndHS = SocketInHand.TransformPosition(EndCm);
	Out.GripRadiusCm = RadiusCm;
	Out.FingerRadiusCm = FingerCapsuleRadiusCm;
	Out.bValid = RadiusCm > 0.f;
	return Out;
}
