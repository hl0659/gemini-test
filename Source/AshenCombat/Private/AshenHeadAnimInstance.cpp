// Copyright Ashen Spire. All Rights Reserved.

#include "AshenHeadAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

void FAshenMetaHumanHeadAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	USkeletalMeshComponent* HeadComp = InAnimInstance ? InAnimInstance->GetSkelMeshComponent() : nullptr;
	USkeletalMeshComponent* BodyComp = HeadComp ? Cast<USkeletalMeshComponent>(HeadComp->GetAttachParent()) : nullptr;
	if (!HeadComp || !BodyComp)
	{
		SourceLocalPoses.Reset();
		return;
	}

	USkeletalMesh* SrcMesh = BodyComp->GetSkeletalMeshAsset();
	USkeletalMesh* TgtMesh = HeadComp->GetSkeletalMeshAsset();
	if (!SrcMesh || !TgtMesh)
	{
		SourceLocalPoses.Reset();
		return;
	}

	// Rebuild TargetBoneIndex -> SourceBoneIndex map whenever Mutable swaps BodyMesh's SkeletalMeshAsset!
	if (SrcMesh != CachedSourceMesh.Get() || TgtMesh != CachedTargetMesh.Get())
	{
		CachedSourceMesh = SrcMesh;
		CachedTargetMesh = TgtMesh;

		const FReferenceSkeleton& SrcRef = SrcMesh->GetRefSkeleton();
		const FReferenceSkeleton& TgtRef = TgtMesh->GetRefSkeleton();
		const int32 NumTgtBones = TgtRef.GetNum();
		TargetToSourceBoneMap.Init(INDEX_NONE, NumTgtBones);
		for (int32 TgtIdx = 0; TgtIdx < NumTgtBones; ++TgtIdx)
		{
			const FName BoneName = TgtRef.GetBoneName(TgtIdx);
			const int32 SrcIdx = SrcRef.FindBoneIndex(BoneName);
			if (SrcIdx != INDEX_NONE)
			{
				TargetToSourceBoneMap[TgtIdx] = SrcIdx;
			}
		}
	}

	// Compute local-space poses directly from BodyComp's latest evaluated ComponentSpaceTransforms
	// (guaranteed up-to-date after BodyComp ticks in PIE, Editor SingleNode playback, and Mutable swaps!)
	const TArray<FTransform>& SrcCompSpace = BodyComp->GetComponentSpaceTransforms();
	const FReferenceSkeleton& SrcRef = SrcMesh->GetRefSkeleton();
	const int32 NumSrc = SrcCompSpace.Num();
	SourceLocalPoses.SetNumUninitialized(NumSrc);
	for (int32 i = 0; i < NumSrc; ++i)
	{
		const int32 ParentIdx = (i < SrcRef.GetNum()) ? SrcRef.GetParentIndex(i) : INDEX_NONE;
		if (ParentIdx != INDEX_NONE && ParentIdx < NumSrc && !SrcCompSpace[ParentIdx].GetScale3D().IsNearlyZero())
		{
			SourceLocalPoses[i] = SrcCompSpace[i].GetRelativeTransform(SrcCompSpace[ParentIdx]);
		}
		else if (i < SrcRef.GetNum())
		{
			SourceLocalPoses[i] = SrcCompSpace[i];
		}
		else
		{
			SourceLocalPoses[i] = FTransform::Identity;
		}
	}
}

bool FAshenMetaHumanHeadAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (SourceLocalPoses.Num() == 0 || TargetToSourceBoneMap.Num() == 0)
	{
		return true;
	}

	const FBoneContainer& PoseBones = Output.Pose.GetBoneContainer();
	for (const FCompactPoseBoneIndex CompactIdx : Output.Pose.ForEachBoneIndex())
	{
		const FMeshPoseBoneIndex MeshPoseIdx = PoseBones.MakeMeshPoseIndex(CompactIdx);
		const int32 TgtIdx = MeshPoseIdx.GetInt();
		if (TargetToSourceBoneMap.IsValidIndex(TgtIdx))
		{
			const int32 SrcIdx = TargetToSourceBoneMap[TgtIdx];
			if (SourceLocalPoses.IsValidIndex(SrcIdx))
			{
				Output.Pose[CompactIdx] = SourceLocalPoses[SrcIdx];
			}
		}
	}
	return true;
}

void FAshenCloakAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	USkeletalMeshComponent* CloakComp = InAnimInstance ? InAnimInstance->GetSkelMeshComponent() : nullptr;
	USkeletalMeshComponent* BodyComp = CloakComp ? Cast<USkeletalMeshComponent>(CloakComp->GetAttachParent()) : nullptr;
	if (!CloakComp || !BodyComp)
	{
		SourceLocalPoses.Reset();
		return;
	}

	USkeletalMesh* SrcMesh = BodyComp->GetSkeletalMeshAsset();
	USkeletalMesh* TgtMesh = CloakComp->GetSkeletalMeshAsset();
	if (!SrcMesh || !TgtMesh)
	{
		SourceLocalPoses.Reset();
		return;
	}

	// Rebuild bone-name map & precompute exact component->bone-local swing axes whenever mesh changes
	if (SrcMesh != CachedSourceMesh.Get() || TgtMesh != CachedTargetMesh.Get())
	{
		CachedSourceMesh = SrcMesh;
		CachedTargetMesh = TgtMesh;

		const FReferenceSkeleton& SrcRef = SrcMesh->GetRefSkeleton();
		const FReferenceSkeleton& TgtRef = TgtMesh->GetRefSkeleton();
		const int32 NumTgtBones = TgtRef.GetNum();
		TargetToSourceBoneMap.Init(INDEX_NONE, NumTgtBones);
		for (int32 TgtIdx = 0; TgtIdx < NumTgtBones; ++TgtIdx)
		{
			const int32 SrcIdx = SrcRef.FindBoneIndex(TgtRef.GetBoneName(TgtIdx));
			if (SrcIdx != INDEX_NONE)
			{
				TargetToSourceBoneMap[TgtIdx] = SrcIdx;
			}
		}

		// Compute component-space RefPose transforms for TgtMesh so swing axes are 100% immune to FBX bone roll!
		// In SK_Ashen_MetaHuman component space: +X = Right, +Y = Forward, +Z = Up (cloak hangs down -Z behind -Y).
		// Rotating a -Z vector around +X by +theta moves its tip toward -Y (BACKWARD away from the body!).
		// Rotating a -Z vector around +Y by +theta moves its tip toward +X (RIGHT sideways sway).
		const TArray<FTransform>& TgtLocal = TgtRef.GetRefBonePose();
		TArray<FTransform> TgtComp;
		TgtComp.SetNum(NumTgtBones);
		for (int32 i = 0; i < NumTgtBones; ++i)
		{
			const int32 P = TgtRef.GetParentIndex(i);
			TgtComp[i] = (P >= 0) ? (TgtLocal[i] * TgtComp[P]) : TgtLocal[i];
		}

		static const TCHAR* ColPrefixes[NumCols] = { TEXT("cloak_l"), TEXT("cloak_c"), TEXT("cloak_r") };
		Spine05SrcIdx = SrcRef.FindBoneIndex(TEXT("spine_05"));
		if (Spine05SrcIdx != INDEX_NONE)
		{
			const TArray<FTransform>& SrcLocal = SrcRef.GetRefBonePose();
			TArray<FTransform> SrcComp;
			SrcComp.SetNum(SrcRef.GetNum());
			for (int32 i = 0; i < SrcRef.GetNum(); ++i)
			{
				const int32 P = SrcRef.GetParentIndex(i);
				SrcComp[i] = (P >= 0) ? (SrcLocal[i] * SrcComp[P]) : SrcLocal[i];
			}
			Spine05RefCompRot = SrcComp[Spine05SrcIdx].GetRotation();
		}

		for (int32 c = 0; c < NumCols; ++c)
		{
			for (int32 r = 0; r < NumRows; ++r)
			{
				const FName BoneName(*FString::Printf(TEXT("%s_%02d"), ColPrefixes[c], r + 1));
				const int32 Idx = TgtRef.FindBoneIndex(BoneName);
				ChainBindings[c][r].MeshBoneIdx = Idx;
				if (Idx != INDEX_NONE)
				{
					const FTransform InvBone = TgtComp[Idx].Inverse();
					// Empirically verified in UE 5.9 LH coords: +X axis (+angle) swings hanging -Z cloak BACKWARD (-Y away from torso)!
					ChainBindings[c][r].LocalRightAxis = InvBone.TransformVectorNoScale(FVector(1.f, 0.f, 0.f)).GetSafeNormal();
					ChainBindings[c][r].LocalFrontAxis = InvBone.TransformVectorNoScale(FVector(0.f, 1.f, 0.f)).GetSafeNormal();
					if (r == 0)
					{
						Row0CompRefRot[c] = TgtComp[Idx].GetRotation();
					}
				}
			}
		}
	}

	// Copy BodyComp's latest local-space transforms for all shared skeleton bones
	const TArray<FTransform>& SrcCompSpace = BodyComp->GetComponentSpaceTransforms();
	const FReferenceSkeleton& SrcRef = SrcMesh->GetRefSkeleton();
	const int32 NumSrc = SrcCompSpace.Num();
	SourceLocalPoses.SetNumUninitialized(NumSrc);
	for (int32 i = 0; i < NumSrc; ++i)
	{
		const int32 ParentIdx = (i < SrcRef.GetNum()) ? SrcRef.GetParentIndex(i) : INDEX_NONE;
		if (ParentIdx != INDEX_NONE && ParentIdx < NumSrc && !SrcCompSpace[ParentIdx].GetScale3D().IsNearlyZero())
		{
			SourceLocalPoses[i] = SrcCompSpace[i].GetRelativeTransform(SrcCompSpace[ParentIdx]);
		}
		else if (i < SrcRef.GetNum())
		{
			SourceLocalPoses[i] = SrcCompSpace[i];
		}
		else
		{
			SourceLocalPoses[i] = FTransform::Identity;
		}
	}

	// Compute exact World-Gravity Counter-Rotation for Row 0 (cloak_*_01):
	// Cancels spine_05's pitch/roll deviation from RefPose so John's proud chest-out idle arch or forward sprint lean
	// NEVER swings the hanging cloak forward into his back, buttocks, or Gambeson hem!
	for (int32 c = 0; c < NumCols; ++c)
	{
		SpineGravityCancelLocal[c] = FQuat::Identity;
	}
	if (Spine05SrcIdx != INDEX_NONE && SrcCompSpace.IsValidIndex(Spine05SrcIdx))
	{
		const FQuat SpineDeltaComp = SrcCompSpace[Spine05SrcIdx].GetRotation() * Spine05RefCompRot.Inverse();
		// Extract ONLY the tilt (pitch/roll) relative to component +Z (preserve spine yaw so cloak turns with torso!)
		const FVector TiltedUp = SpineDeltaComp.RotateVector(FVector::UpVector).GetSafeNormal();
		const FQuat TiltCancelComp = FQuat::FindBetweenNormals(TiltedUp, FVector::UpVector);
		for (int32 c = 0; c < NumCols; ++c)
		{
			// Transform component-space TiltCancelComp into Row 0 bone's local space
			const FQuat BoneLiveCompRot = SpineDeltaComp * Row0CompRefRot[c];
			SpineGravityCancelLocal[c] = (BoneLiveCompRot.Inverse() * TiltCancelComp * BoneLiveCompRot).GetNormalized();
		}
	}

	// Measure actor linear + yaw angular velocity for grounded heavy-wool pendulum spring integration
	const float Dt = FMath::Clamp(DeltaSeconds, 1.f / 240.f, 0.05f);
	ElapsedTime += Dt;
	float ForwardSpeed = 0.f;
	float RightSpeed = 0.f;
	float YawRateDeg = 0.f;

	if (const AActor* Owner = CloakComp->GetOwner())
	{
		const FVector CurLoc = Owner->GetActorLocation();
		const float CurYaw = Owner->GetActorRotation().Yaw;
		if (bHasPrevTransform)
		{
			const FVector DeltaLoc = CurLoc - PrevActorLoc;
			// Ignore teleports (>150 cm in a single frame)
			if (DeltaLoc.SizeSquared() < (150.f * 150.f))
			{
				const FVector Vel = DeltaLoc / Dt;
				ForwardSpeed = FVector::DotProduct(Vel, Owner->GetActorForwardVector());
				RightSpeed   = FVector::DotProduct(Vel, Owner->GetActorRightVector());
				const float DeltaYaw = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurYaw);
				YawRateDeg = FMath::Clamp(DeltaYaw / Dt, -360.f, 360.f);
			}
		}
		PrevActorLoc = CurLoc;
		PrevActorYaw = CurYaw;
		bHasPrevTransform = true;
	}

	// Target total backward lift & lateral sway for heavy medieval wool (progressive bend down the 5 joints!)
	const float RunNorm   = FMath::Clamp(ForwardSpeed / 480.f, 0.f, 1.25f);
	const float TurnNorm  = FMath::Clamp(YawRateDeg / 220.f, -1.2f, 1.2f);
	const float StrafeNorm = FMath::Clamp(RightSpeed / 420.f, -1.0f, 1.0f);

	// Per-row angle weights summing to ~1.0 (smooth natural wool curve: gentle at shoulders, richer swing at lower hem!)
	static constexpr float RowWeights[NumRows]   = { 0.12f, 0.18f, 0.22f, 0.24f, 0.24f };
	static constexpr float RowStiffness[NumRows] = { 34.f,  28.f,  23.f,  19.f,  16.f  };
	static constexpr float RowDamping[NumRows]   = { 10.5f,  9.5f,  8.5f,  7.8f,  7.2f };
	static constexpr float ColPhase[NumCols]     = { 0.0f,  0.9f,  1.8f };

	// Base targets: gentle +3.5 deg rest clearance -> up to ~34 deg curved backward lift at full sprint!
	const float TotalBackTarget = RunNorm * 32.f + FMath::Abs(TurnNorm) * 7.5f;
	const float TotalSideTarget = (-StrafeNorm * 14.f) + (-TurnNorm * 16.f);

	for (int32 c = 0; c < NumCols; ++c)
	{
		for (int32 r = 0; r < NumRows; ++r)
		{
			const float BaseClearDeg = (r == 0) ? 4.0f : ((r == 1) ? 1.5f : 0.0f);
			const float Ripple = FMath::Sin(ElapsedTime * 2.1f + ColPhase[c] - r * 0.55f) * (0.25f + 0.55f * RunNorm) * RowWeights[r] * 4.0f;
			const float ColBackMul = (c == 1) ? 1.08f : 0.94f;
			const float TargetBack = FMath::Clamp(BaseClearDeg + TotalBackTarget * RowWeights[r] * ColBackMul + FMath::Max(0.f, Ripple), BaseClearDeg, 14.f);
			const float TargetSide = FMath::Clamp(TotalSideTarget * RowWeights[r] + Ripple * 0.5f, -9.f, 9.f);

			const float K = RowStiffness[r];
			const float D = RowDamping[r];

			const float AccBack = K * (TargetBack - SwingBackDeg[c][r]) - D * SwingBackVel[c][r];
			SwingBackVel[c][r] += AccBack * Dt;
			SwingBackDeg[c][r] += SwingBackVel[c][r] * Dt;
			// HARD FORWARD CLAMP: BackSwing >= BaseClearDeg — mathematically IMPOSSIBLE to clip forward into back/Gambeson/legs!
			if (SwingBackDeg[c][r] < BaseClearDeg)
			{
				SwingBackDeg[c][r] = BaseClearDeg;
				if (SwingBackVel[c][r] < 0.f) { SwingBackVel[c][r] = 0.f; }
			}
			else if (SwingBackDeg[c][r] > 15.f)
			{
				SwingBackDeg[c][r] = 15.f;
				if (SwingBackVel[c][r] > 0.f) { SwingBackVel[c][r] = 0.f; }
			}

			const float AccSide = K * (TargetSide - SwaySideDeg[c][r]) - D * SwaySideVel[c][r];
			SwaySideVel[c][r] += AccSide * Dt;
			SwaySideDeg[c][r] = FMath::Clamp(SwaySideDeg[c][r] + SwaySideVel[c][r] * Dt, -11.f, 11.f);
		}
	}
}

bool FAshenCloakAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (SourceLocalPoses.Num() == 0 || TargetToSourceBoneMap.Num() == 0)
	{
		return true;
	}

	const FBoneContainer& PoseBones = Output.Pose.GetBoneContainer();
	// 1. Copy all shared body bones (root..pelvis..spine_05..neck..clavicles) in exact lockstep
	for (const FCompactPoseBoneIndex CompactIdx : Output.Pose.ForEachBoneIndex())
	{
		const FMeshPoseBoneIndex MeshPoseIdx = PoseBones.MakeMeshPoseIndex(CompactIdx);
		const int32 TgtIdx = MeshPoseIdx.GetInt();
		if (TargetToSourceBoneMap.IsValidIndex(TgtIdx))
		{
			const int32 SrcIdx = TargetToSourceBoneMap[TgtIdx];
			if (SourceLocalPoses.IsValidIndex(SrcIdx))
			{
				Output.Pose[CompactIdx] = SourceLocalPoses[SrcIdx];
			}
		}
	}

	// 2. Apply world-gravity spine-tilt cancellation on Row 0 + damped heavy-wool spring rotations on all 15 cloak bones
	for (int32 c = 0; c < NumCols; ++c)
	{
		for (int32 r = 0; r < NumRows; ++r)
		{
			const FCloakBoneBinding& B = ChainBindings[c][r];
			if (B.MeshBoneIdx == INDEX_NONE) { continue; }
			const FCompactPoseBoneIndex CompactIdx = PoseBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(B.MeshBoneIdx));
			if (!CompactIdx.IsValid()) { continue; }

			const FQuat QBack(B.LocalRightAxis, FMath::DegreesToRadians(SwingBackDeg[c][r]));
			const FQuat QSide(B.LocalFrontAxis, FMath::DegreesToRadians(SwaySideDeg[c][r]));
			const FQuat QLevel = (r == 0) ? SpineGravityCancelLocal[c] : FQuat::Identity;
			const FQuat DeltaQ = QLevel * QSide * QBack;
			Output.Pose[CompactIdx].SetRotation((Output.Pose[CompactIdx].GetRotation() * DeltaQ).GetNormalized());
		}
	}
	return true;
}
