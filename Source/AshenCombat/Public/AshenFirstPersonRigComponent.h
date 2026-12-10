// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatComponent.h"
#include "Components/ActorComponent.h"
#include "AshenFirstPersonRigComponent.generated.h"

class AAshenCharacter;
class UAnimSequence;
class USkeletalMeshComponent;
struct FMinimalViewInfo;

/**
 * First-person Split-Rig logic for AAshenCharacter: Body1P / Arms1P visibility + look-down eye blend, agility turn-in-place,
 * procedural sway / bob / breath / landing-dip / sprint-tuck pivot kinesthetics, combat camera feel (CalcCamera helper),
 * Arms1P phase-lock + hitstop sync, canonical full-body mesh setup and compatible-anim playback.
 *
 * The camera / pivot / mesh subobjects (FirstPersonCamera, Arms1PRigPivot, FirstPersonArmsMesh, FirstPersonBodyMesh,
 * FirstPersonWeaponMeshComp, FullBodyHeadMeshComp, WeaponMeshComp, blade trails) stay default subobjects on the character so
 * CDO / serialized / test component hierarchies are unchanged. Rig state shared with input, combat handlers and the AnimInstance
 * stays on the character (this component is its friend); the component carries the logic and is driven from the character's Tick.
 */
UCLASS(ClassGroup = (Ashen))
class ASHENCOMBAT_API UAshenFirstPersonRigComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenFirstPersonRigComponent();

	/** Continuous phase-locked animation time for Arms1P combo clips (shared with the character's combat-phase handler). */
	static float ComputePhaseLockedComboAnimTime(
		const FAshenComboNode& Node,
		EAshenCombatPhase Phase,
		float PhaseAlpha,
		float AnimLen,
		bool bIsHeavy,
		float HoldSec);

	void SetupCanonicalFullBodyMesh();
	void SyncArms1PEquipmentBinding();
	void UpdateFirstPersonBodyState(float DeltaTime, bool bForceImmediate = false);
	void UpdateCameraAndFootsteps(float DeltaTime);

	/** Per-frame hitstop freeze, heavy-apex hold and Arms1P phase-lock against the CombatComponent clock. */
	void SyncCombatAnimationState();

	float ComputeKickCameraPitchDipDeg() const;
	/** Local-viewer combat camera feel applied on top of the pawn camera (called from AAshenCharacter::CalcCamera). */
	void ApplyCombatCameraFeel(float DeltaTime, FMinimalViewInfo& OutResult);

	void Set1PGuardHeightOverrideCm(float InOffsetCm);
	void Clear1PGuardHeightOverride();

	bool PlayCompatibleAnimOnMesh(USkeletalMeshComponent* TargetMesh, UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const;
	bool PlayCompatibleBodyAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const;
	bool PlayCompatibleFirstPersonArmsAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const;

private:
	AAshenCharacter* GetCharacterOwner() const;
};
