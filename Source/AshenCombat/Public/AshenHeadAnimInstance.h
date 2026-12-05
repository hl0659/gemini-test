// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AshenHeadAnimInstance.generated.h"

class USkeletalMesh;

/**
 * AnimInstanceProxy that drives MetaHuman Face_Archetype_Skeleton heads (875 bones)
 * by copying exact local-space bone transforms (root..pelvis..spine..neck..head) from
 * the attached parent BodyMesh while letting all 700+ child FACIAL_* bones inherit head FK cleanly!
 * Works identically in real PIE, Mutable mesh swaps, and offscreen Editor Studio captures.
 */
USTRUCT()
struct ASHENCOMBAT_API FAshenMetaHumanHeadAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FAshenMetaHumanHeadAnimInstanceProxy() = default;
	explicit FAshenMetaHumanHeadAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	/** Snapshot of parent BodyMesh local-space bone transforms captured on the game thread in PreUpdate. */
	TArray<FTransform> SourceLocalPoses;

	/** Map: Target MeshBoneIndex (Face_Archetype_Skeleton) -> Source MeshBoneIndex (BodyMesh / Mutable mesh). */
	TArray<int32> TargetToSourceBoneMap;

	TWeakObjectPtr<USkeletalMesh> CachedSourceMesh;
	TWeakObjectPtr<USkeletalMesh> CachedTargetMesh;
};

UCLASS()
class ASHENCOMBAT_API UAshenMetaHumanHeadAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override
	{
		return new FAshenMetaHumanHeadAnimInstanceProxy(this);
	}

	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override
	{
		delete InProxy;
	}
};

/**
 * AAA Action-RPG Heavy-Wool Cloak Spring Bone-Chain AnimInstanceProxy (Elden Ring / Vermintide style).
 * Copies John's live spine/collar/shoulder pose from the attached BodyMesh (lockstep across Mutable swaps),
 * then drives the 3x5 cloak bone chain (`cloak_{l,c,r}_01..05`) with a damped 2nd-order spring pendulum
 * and a HARD forward angle clamp (BackSwing >= 0 deg) so the heavy wool NEVER clips forward into the back/legs,
 * NEVER crumples into foil craters, and settles smoothly under gravity!
 */
USTRUCT()
struct ASHENCOMBAT_API FAshenCloakAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FAshenCloakAnimInstanceProxy() = default;
	explicit FAshenCloakAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	static constexpr int32 NumCols = 3; // 0=left, 1=center, 2=right
	static constexpr int32 NumRows = 5; // 01..05 top-to-bottom

	struct FCloakBoneBinding
	{
		int32 MeshBoneIdx = INDEX_NONE;
		FVector LocalRightAxis = FVector(1.f, 0.f, 0.f);   // Axis for backward pitch lift (+angle swings cloak backward -Y!)
		FVector LocalFrontAxis = FVector(0.f, 1.f, 0.f);   // Axis for lateral sway (+angle swings cloak sideways)
	};

	TArray<FTransform> SourceLocalPoses;
	TArray<int32> TargetToSourceBoneMap;
	TWeakObjectPtr<USkeletalMesh> CachedSourceMesh;
	TWeakObjectPtr<USkeletalMesh> CachedTargetMesh;

	FCloakBoneBinding ChainBindings[NumCols][NumRows];
	int32 Spine05SrcIdx = INDEX_NONE;
	FQuat Spine05RefCompRot = FQuat::Identity;
	FQuat Row0CompRefRot[NumCols] = { FQuat::Identity, FQuat::Identity, FQuat::Identity };
	FQuat SpineGravityCancelLocal[NumCols] = { FQuat::Identity, FQuat::Identity, FQuat::Identity };

	float SwingBackDeg[NumCols][NumRows] = {};
	float SwingBackVel[NumCols][NumRows] = {};
	float SwaySideDeg[NumCols][NumRows]  = {};
	float SwaySideVel[NumCols][NumRows]  = {};

	FVector PrevActorLoc = FVector::ZeroVector;
	float PrevActorYaw = 0.f;
	float ElapsedTime = 0.f;
	bool bHasPrevTransform = false;
};

UCLASS()
class ASHENCOMBAT_API UAshenCloakAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override
	{
		return new FAshenCloakAnimInstanceProxy(this);
	}

	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override
	{
		delete InProxy;
	}
};
