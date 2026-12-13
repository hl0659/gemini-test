// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenEnemyAnimBuilder.generated.h"

/**
 * Deterministic editor builder for A2 Enemy 3P Animation Foundation assets on SK_Ashen_MetaHuman:
 * - /Game/Art/Animations/Enemy3P/BS_Enemy3P_CombatLocomotion (2D Directional Walk/Run BlendSpace)
 * - /Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_* (14 DefaultSlot AnimMontages with authored
 *   UAshenANS_AttackPhaseWindow & Windup-only UAnimNotifyState_MotionWarping notifies)
 * - /Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P (compiled AnimBlueprint parented to UAshenEnemyAnimInstance)
 */
UCLASS()
class ASHENEDITOR_API UAshenEnemyAnimBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildEnemy3PAnimFoundation();

	/** Builds Floor 1 Goblin BS_Goblin_CombatLocomotion, AM_Goblin_* montages (from Config/Animation/Goblin_MontageTimings.json), and ABP_Ashen_Goblin. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildGoblinAnimFoundation();

	/** Builds Floor 1 Ash Hound BS_AshHound_Locomotion, AM_AshHound_* montages (from Config/Animation/AshHound_MontageTimings.json), and ABP_Ashen_AshHound. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildAshHoundAnimFoundation();

	/** Generates SKM_Monster_Goblin_Floor1_PhysicsAsset with MinBoneSize=2cm, locks Skeleton translation retargeting, and fails closed if any of the 13 core/gore bones lacks a physics body or parent constraint. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildGoblinPhysicsAssetAndVerifyGoreBones(class USkeletalMesh* SkelMesh);

	/** Builds a limb-only PhysicsAsset containing ONLY RootLimbBone and its descendants (zero phantom torso/head bodies). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BuildGoblinGibPhysicsAsset(class USkeletalMesh* GibSkelMesh, FName RootLimbBone);

	/** Bakes a smooth Hermite-cubic +Y forward root-motion lunge strictly during [StartSec..EndSec] (holding flat after EndSec so Active/Recovery have 0 overrun). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool BakeWindupRootMotionLunge(class UAnimSequence* Sequence, float StartSec, float EndSec, float ForwardDistCm);

	/** Trims an AnimSequence cleanly to [StartSec..EndSec] across all bone tracks (for long multi-move vault takes so windup sync stays inside 0.25x..3.0x). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool TrimAnimSequenceWindow(class UAnimSequence* Sequence, float StartSec, float EndSec);

	/** Shifts a single bone track's Z translation by DeltaZCm across all frames (e.g. grounding a prone crawl clip to floor Z). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool OffsetBoneTrackZ(class UAnimSequence* Sequence, FName BoneName, float DeltaZCm);

	/**
	 * Prepends a predatory quadruped crouch-coil windup onto an attack AnimSequence (zero forward root drift during coil,
	 * pelvis dropped back/down onto haunches, fangs bared) and optionally scales post-coil forward root-motion travel.
	 */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Editor|EnemyAnim")
	static bool PrependQuadrupedCoilWindup(
		class UAnimSequence* Sequence,
		FName RootMotionBone,
		FName PelvisBone,
		FName JawBone,
		float CoilDurationSec = 0.42f,
		float PelvisDropCm = 16.f,
		float PelvisPullBackCm = 12.f,
		float RootMotionScale = 1.0f,
		float MinForwardLungeCm = 0.f);
};
